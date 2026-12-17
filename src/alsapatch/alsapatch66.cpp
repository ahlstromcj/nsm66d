/*
 * Copyright (C) 2007 Jonathan Moore Liles
 *
 *  This file is derived from Liles' asspatch.c from
 *  https://sourceforge.net/projects/asspatch/.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by the
 *  Free Software Foundation; either version 2 of the License, or (at your
 *  option) any later version.
 *
 *  This program is distributed in the hope that it will be useful, but
 *  WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General
 *  Public License for more details.
 *
 *  You should have received a copy of the GNU General
 *  Public License along with this program; if not, write to the
 *  Free Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 * asspatch.c April, 2007
 *
 * Alsa Sequencer aSyncronous PATCHbay.
 */

/**
 * \file          alsapatch66.cpp
 *
 *    This module refactors the endpoing class to replace C code with
 *    C++ code.
 *
 * \library       alsapatch66 application
 * \author        Chris Ahlstrom and other authors; see documentation
 * \date          2026-12-10
 * \updates       2026-12-17
 * \version       $Revision$
 * \license       GNU GPL v2 or above
 *
 *     This program is just like ASSPatch, except that it works with Jack
 *     ports (audio and MIDI).
 *
 *  How this application works:
 *
 *      -   Get the command-line options.
 *      -   Create the JACK client and JACK ringbuffer.
 *      -   more...
 */

#include <algorithm>                    /* std::sort()                      */
#include <cerrno>                       /* #include <errno.h>               */
#include <csignal>                      /* std::signal() and <signal.h>     */
#include <cstring>                      /* std::strerror()                  */
#include <cstdlib>                      /* std::getenv(), std::rand()       */
#include <getopt.h>
#include <alsa/asoundlib.h>

#include <signal.h>
#include <getopt.h>

#include "alsapatch66.hpp"              /* application data types           */
#include "cfg/appinfo.hpp"              /* cfg66: cfg::set_client_name()    */
#include "osc/lowrapper.hpp"            /* nsm66: LO_TT_IMMEDIATE_2         */
#include "osc/messages.hpp"             /* nsm66: osc::tag enumeration      */
#include "util/msgfunctions.hpp"        /* cfg66: util::info_printf()       */
#include "util/filefunctions.hpp"       /* cfg66: util::file_write_lines()  */
#include "util/strfunctions.hpp"        /* cfg66: util::string_asprintf()   */

#if 0
#include "nsm/helpers.hpp"              /* nsm66: nsm::session_triplets     */
#endif

snd_seq_t * s_seq { nullptr };

int s_daemonize { 0 };
int s_port { -1 };

const std::string s_defaultconffile { ".ap-patchbay" };
const std::string s_defaultsnapfile { ".ap-snapshot" };

std::string s_conffile { s_defaultconffile };
std::string s_snapfile { s_defaultsnapfile };

#define CLIENT_NAME "AlsaPatch"
#define VERSION    "0.1"

/**
 * Register client with ALSA
 */

snd_seq_t *
open_client (const std::string & name)
{
    snd_seq_t * handle;
    int err { snd_seq_open(&handle, "default", SND_SEQ_OPEN_DUPLEX, 0) };
    if (err < 0)
        return nullptr;

    snd_seq_set_client_name(handle, CSTR(name));
    return handle;
}

/**
 * Create an output port and return the ID
 */

int
open_output_port (snd_seq_t * handle)
{
    return snd_seq_create_simple_port
    (
        handle, "announce",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE |
            SND_SEQ_PORT_CAP_NO_EXPORT,
        SND_SEQ_PORT_TYPE_APPLICATION
    );
}

static struct patch_record * s_patch_list { nullptr };

/**
 * Pretty-print patch relationship of /pr/
 */

void
print_patch (patch_record * pr, bool mode)
{
    printf
    (
        "%s from '%s:%s' to '%s:%s'\n", mode ? ">>" : "::",
        pr->src.client, pr->src.s_port,
        pr->dst.client, pr->dst.s_port
    );
}

void
enqueue (patch_record * pr)
{
    pr->next = s_patch_list;
    s_patch_list = pr;
}

void
dequeue (patch_record * pr)
{
    if (is_nullptr(pr))
        return;

    free(pr->src.s_port);
    free(pr->dst.s_port);
    free(pr->src.client);
    free(pr->dst.client);
    free(pr);
}

/**
 * Crudely parse configuration file named by /file/ using fscanf
 */

bool
read_config (const std::string & file)
{
    FILE * fp;
    int i { 0 };
    patch_record * pr;
    char * leftc;
    char * rightc;
    char * leftp;
    char * rightp;
    char dir[3];
    if (NULL == (fp = fopen(CSTR(file), "r")))
        return false;

    while (not_nullptr(s_patch_list))
    {
        pr = s_patch_list;
        s_patch_list = pr->next;
        dequeue(pr);
    }
    while (! feof(fp) && ! ferror(fp))
    {
        int retval
        {
            fscanf
            (
                fp, " %a[^:]:%a[^|] |%1[<>|] %a[^:]:%a[^\n]",
                &leftc, &leftp, dir, &rightc, &rightp
            )
        };
        ++i;

        if ( retval == EOF )
            break;

        if (retval != 5)
        {
            printf("Bad patch line %i.\n", i);
            continue;
        }

        /* trim space */

        for (int j = strlen(leftp) - 1; j > 0; --j)
        {
            if (leftp[j] == ' ' || leftp[j] == '\t')
                 leftp[j] = 0;
            else
                break;
        }

        dir[2] = 0;
        pr = malloc( sizeof(patch_record));
        switch (*dir)
        {
            case '<':

                pr->src.client = rightc;
                pr->src.s_port = rightp;
                pr->dst.client = leftc;
                pr->dst.s_port = leftp;
                enqueue(pr);
                break;

            case '>':

                pr->src.client = leftc;
                pr->src.s_port = leftp;
                pr->dst.client = rightc;
                pr->dst.s_port = rightp;
                enqueue(pr);
                break;

            case '|':

                pr->src.client = rightc;
                pr->src.s_port = rightp;
                pr->dst.client = leftc;
                pr->dst.s_port = leftp;
                enqueue(pr);
                pr = malloc(sizeof(patch_record));
                pr->src.client = strdup(leftc);
                pr->src.s_port = strdup(leftp);
                pr->dst.client = strdup(rightc);
                pr->dst.s_port = strdup(rightp);
                enqueue(pr);
                break;

            default:

                fprintf
                (
                    stderr, "Invalid token '|%s' at line %i of %s!",
                    dir, i, file
                );
                free(pr);
                continue;
        }
    }
    fclose(fp);
    return true;
}

/**
 * snd_seq_parse_address() stupidly interprets client names, but not port
 * names (only numeric). This functino does the inverse, supporting names and
 * numbers for ports, but only names for clients.
 */

int
parse_address( snd_seq_addr_t *addr, const char *client, const char *port )
{
    snd_seq_client_info_t * cinfo;
    snd_seq_port_info_t * pinfo;
    snd_seq_client_info_alloca(&cinfo);
    snd_seq_port_info_alloca(&pinfo);
    snd_seq_client_info_set_client(cinfo, -1);

    /*
     * For each client.
     */

    while (snd_seq_query_next_client(s_seq, cinfo) >= 0)
    {
        /*
         * Is it not our client?
         */

        if (strcmp(snd_seq_client_info_get_name(cinfo), client))
            continue;

        snd_seq_port_info_set_client
        (
            pinfo, snd_seq_client_info_get_client(cinfo)
        );
        snd_seq_port_info_set_port(pinfo, -1);
        addr->client = snd_seq_port_info_get_client( pinfo );
        if ( std::isdigit(*s_port))
        {
            int i;
            if ((i = std::atoi(s_port)) < 0)
            {
                return -EINVAL;
            }
            else
            {
                addr->s_port = i;           /* this is the one! */
                return 0;
            }
        }

        /*
         * For each port.
         */

        while (snd_seq_query_next_port(s_seq, pinfo) >= 0)
        {
            if (! strcmp(snd_seq_port_info_get_name(pinfo), s_port))
            {
                /*
                 * This is the one!
                 */

                addr->s_port = snd_seq_port_info_get_port(pinfo);
                return 0;
            }
        }
    }
    return -ENOENT;
}

/**
 * Attempt to make connection between endpoints named in patch record /pr/
 */

bool
connect_path ( struct patch_record *pr )
{
    bool result { false };
    snd_seq_addr_t sender;
    snd_seq_addr_t receiver;
    snd_seq_port_subscribe_t * subs;

    if ( parse_address( &sender, 
                                    pr->src.client,
                                    pr->src.s_port ) < 0 )
        return 0;
    if ( parse_address( &receiver, 
                                    pr->dst.client,
                                    pr->dst.s_port ) < 0 )
        return 0;

    snd_seq_port_subscribe_alloca( &subs );
    snd_seq_port_subscribe_set_sender( subs, &sender );
    snd_seq_port_subscribe_set_dest( subs, &receiver );
     snd_seq_port_subscribe_set_exclusive( subs, 0 );
    snd_seq_port_subscribe_set_queue(subs, 0 );
    snd_seq_port_subscribe_set_time_update(subs, 0 );
    snd_seq_port_subscribe_set_time_real(subs, 0 );

    if
    (
        snd_seq_get_port_subscription(s_seq, subs) != 0 &&
            snd_seq_subscribe_port(s_seq, subs) == 0
    )
    {
        result = true;
    }
    print_patch(pr, result);
    return result;
}

/**
 * Search patch records for endpoint represented by cinfo and pinfo,
 * subscribing if found.
 */

bool
activate_patch
(
    snd_seq_client_info_t * cinfo,
    snd_seq_port_info_t * pinfo
)
{
    bool result { false };
    const char * client { snd_seq_client_info_get_name(cinfo) };
    const char * port { snd_seq_port_info_get_name(pinfo) };
    patch_record * pr;
    for (pr = s_patch_list; pr; pr = pr->next)
    {
        bool srcb
        {
            ! strcmp(client, pr->src.client) &&
            (
                (
                    std::isdigit(*pr->src.s_port) &&
                    std::atoi(pr->src.s_port) ==
                        snd_seq_port_info_get_port(pinfo)
                ) ||
                    ! strcmp( port, pr->src.s_port )
            )
        };
        bool dstb
        {
            ! strcmp(client, pr->dst.client) &&
            (
                (
                    std::isdigit(*pr->dst.s_port ) &&
                    std::atoi(pr->dst.s_port) ==
                        snd_seq_port_info_get_port(pinfo)
                ) ||
                    ! strcmp(port, pr->dst.s_port)
            )
        };
        if (srcb || dstb)
        {
            connect_path(pr);
            result = true;
        }
    }
    return result;
}

/**
 * Attempt to activate all connections in patch list
 */

void
activate_all_patches ()
{
    patch_record * pr;
    for (pr = s_patch_list; pr; pr = pr->next)
        connect_path(pr);
}

/**
 * Write a snapshot of current subscriptions to file named by /file/
 */

void
snapshot (const std::string & file)
{
    const char * client;
    const char * port;
    FILE * fp;
    snd_seq_client_info_t * cinfo;
    snd_seq_port_info_t * pinfo;
    const snd_seq_addr_t * sender;
    const snd_seq_addr_t * receiver;
    snd_seq_query_subscribe_t * subs;

    snd_seq_query_subscribe_alloca(&subs);
    snd_seq_client_info_alloca(&cinfo);
    snd_seq_port_info_alloca(&pinfo);

    if (NULL == (fp = fopen(CSTR(file), "w")))
    {
        fprintf( stderr, "Error opening snapshot file for writing" );
        return;
    }
    snd_seq_client_info_set_client(cinfo, 0);
    printf("Current Connection Graph:\n");

    /*
     * For each client.
     */

xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx

    while ( snd_seq_query_next_client( s_seq, cinfo ) >= 0 )
    {
        snd_seq_port_info_set_client( pinfo,
                 snd_seq_client_info_get_client( cinfo ));

        snd_seq_port_info_set_port( pinfo, -1 );

        client = snd_seq_client_info_get_name( cinfo );

        /* for each port */
        while ( snd_seq_query_next_port( s_seq, pinfo ) >= 0 )
        {
            sender = snd_seq_port_info_get_addr( pinfo );

            port = snd_seq_port_info_get_name( pinfo );

            snd_seq_query_subscribe_set_root( subs, sender );        
            snd_seq_query_subscribe_set_type( subs, SND_SEQ_QUERY_SUBS_READ );
            snd_seq_query_subscribe_set_index( subs, 0);

            while (snd_seq_query_port_subscribers( s_seq, subs ) >= 0)
            {
                snd_seq_client_info_t *cinfo;
                snd_seq_port_info_t *pinfo;
                snd_seq_client_info_alloca( &cinfo );
                snd_seq_port_info_alloca( &pinfo );

                receiver = snd_seq_query_subscribe_get_addr( subs );
        
                snd_seq_get_any_client_info( s_seq, receiver->client, cinfo );
                snd_seq_get_any_port_info( s_seq, receiver->client,
                                                receiver->s_port, pinfo );

                fprintf( fp, "%s:%s |> %s:%s\n", client, port,
                        snd_seq_client_info_get_name( cinfo ),
                        snd_seq_port_info_get_name( pinfo ) );
                        
                printf( "++ %s:%s |> %s:%s\n", client, port,
                        snd_seq_client_info_get_name( cinfo ),
                        snd_seq_port_info_get_name( pinfo ) );
                                            
                snd_seq_query_subscribe_set_index( subs,
                         snd_seq_query_subscribe_get_index(subs) + 1);
            }
        }
    }

    fclose( fp );
}


void
do_refresh ( void )
{
    activate_all_patches();
}

void
do_snapshot ( void )
{
    snapshot( s_snapfile );
    read_config( s_snapfile );
}

void
do_reload ( void )
{
    read_config( s_conffile );
    activate_all_patches();
}

void die ( int x )
{
    snd_seq_close( s_seq );
    exit( 0 );
}

/** set_traps
 *
 * Handle signals 
 */
void
set_traps ( void )
{
    signal( SIGHUP, die );
    signal( SIGINT, die );
    signal( SIGQUIT, die );
    signal( SIGSEGV, die );
    signal( SIGPIPE, die );
    signal( SIGTERM, die );
}

/** 
 * print help
 */
void
usage ( void )
{
    fprintf( stderr, "Usage: alsapatch [options]\n"
    "Options:\n\n"
        " -h | --help                   Show this message\n"
        " -d | --daemon                 Fork and don't print anything to stdout\n"
        " -c | --config filename        Use patch definitions from filename\n"
        " -s | --snapshot filename      Write snapshots to filename\n"    
        " -a | --action refresh|reload|snapshot\n"
    "\n" );
}

enum { REFRESH    = SND_SEQ_EVENT_USR0,
       RELOAD    = SND_SEQ_EVENT_USR1,
       SNAPSHOT    = SND_SEQ_EVENT_USR2
} action;

/** 
 * process commandline arguments
 */
void
get_args ( int argc, char **argv )
{
    const char *short_opts = "hdc:s:a:";
    const struct option long_opts[] =
    {
        { "help", no_argument, NULL, 'h' },
        { "config", required_argument, NULL, 'c' },
        { "snapshot", required_argument, NULL, 's' },
        { "daemon", no_argument, NULL, 'd' },
        { "action", required_argument, NULL, 'd' },
        { NULL, 0, NULL, 0 }
    };

    int c;

    while ( ( c = getopt_long( argc, argv, short_opts, long_opts, NULL ))
            != -1 )
    {
        switch (c)
        {
            case 'h':
                usage();
                exit(0);
                break;
            case 'c':
                s_conffile = optarg;
                break;
            case 's':
                s_snapfile = optarg;
                break;
            case 'd':
                s_daemonize = 1;
                break;
            case 'a':
                if ( 0 == strcmp( optarg, "refresh" ) )
                    action = REFRESH;
                else
                if ( 0 == strcmp( optarg, "reload" ) )
                    action = RELOAD;
                else
                if ( 0 == strcmp( optarg, "snapshot" ) )
                    action = SNAPSHOT;
                else
                {
                    fprintf( stderr, "Invalid action: \"%s\"!", optarg );
                    exit( 1 );
                }
                break;
        }
    }
}


/**
 * Return a copy of /s/ prefixed by "$HOME/"
 */
const char *
prefix_home ( const char *s )
{
    char *r;

    const char *home = getenv( "HOME" );

    r = malloc( strlen( home ) + strlen( s ) + 2 );

    sprintf( r, "%s/%s", home, s );

    return r;
}

/** main
 *
 */
int
main ( int argc, char **argv )
{
    snd_seq_event_t *ev;
    snd_seq_client_info_t *cinfo;
    snd_seq_port_info_t *pinfo;

    fprintf( stderr, "ASSPatch" " v" VERSION "\n"
             "Copyright (C) 2007 Jonathan Moore Liles.\n" );

    get_args( argc, argv );

    if ( action )
    {
        snd_seq_addr_t addr;
        snd_seq_event_t ev;

        if ( ( s_seq = open_client( "ASSPatchAction" ) ) == NULL )
        {
            fprintf( stderr, "Error opening ALSA sequencer!\n" );
            exit( 1 );
        }

        port = open_output_port( s_seq );

        if ( parse_address( &addr, CLIENT_NAME, "0" ) < 0 )
        {
            fprintf( stderr, "Can't connect to daemon!\n" );
            exit( 1 );
        }

        snd_seq_ev_clear( &ev );
        ev.type = action;

        snd_seq_ev_set_direct( &ev );
        snd_seq_ev_set_source( &ev, port );
        snd_seq_ev_set_dest( &ev, addr.client, addr.s_port );
        snd_seq_event_output_direct( s_seq, &ev );

        snd_seq_close( s_seq );

        exit(0);
    }

    if ( ( s_seq = open_client( CLIENT_NAME ) ) == NULL )
    {
        fprintf( stderr, "Error opening ALSA sequencer!\n" );
        exit( 1 );
    }

    port = open_output_port( s_seq );

    if ( s_conffile == s_defaultconffile )
        s_conffile = prefix_home( s_defaultconffile );
    if ( s_snapfile == s_defaultsnapfile )
        s_snapfile = prefix_home( s_defaultsnapfile );


    /* subscribe to Announce port */
    if ( snd_seq_connect_from( s_seq, port, 0, 1 ) < 0 )
    {
        fprintf( stderr, "Error creating subscription for port %i:%i", 0, 1 );
        exit( 1 );
    }

    if ( ! read_config( s_conffile ) )
        fprintf( stderr, "Could not load patchbay definition:\n"
                         "No subscriptions will be made\n" );

    if ( s_daemonize )
    {
        printf( "Running as daemon...\n" );
        if ( fork() )
            exit( 0 );
        else
        {
            fclose( stdout );
            fclose( stderr );
        }
    }

    printf( "Waiting for clients...\n" );
    activate_all_patches();

    set_traps();

    snd_seq_client_info_alloca( &cinfo );
    snd_seq_port_info_alloca( &pinfo );

    while ( snd_seq_event_input( s_seq, &ev ) >= 0 )
    {

        switch ( ev->type )
        {
            case REFRESH:
                do_refresh();
                snd_seq_free_event( ev );
                continue;
            case RELOAD:
                do_reload();
                snd_seq_free_event( ev );
                continue;
            case SNAPSHOT:
                do_snapshot();
                snd_seq_free_event( ev );
                continue;
            case SND_SEQ_EVENT_PORT_START:
                break;
            default:
                snd_seq_free_event( ev );
                continue;
        }

        snd_seq_get_any_client_info( s_seq, ev->data.addr.client, cinfo );
        snd_seq_get_any_port_info( s_seq, ev->data.addr.client,
                                        ev->data.addr.s_port, pinfo );

        printf( "New endpoint '%s:%s' registered.\n",
            snd_seq_client_info_get_name( cinfo ),
            snd_seq_port_info_get_name(  pinfo ) );


        activate_patch( cinfo, pinfo );

        snd_seq_free_event( ev );
    }

    snd_seq_close( s_seq );

    return 0;
}

/*
 * alsapatch66.cpp
 *
 * vim: sw=4 ts=4 wm=4 et ft=cpp
 */
