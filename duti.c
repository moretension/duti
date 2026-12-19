/* duti: set default handlers for document types based on a settings file. */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "handler.h"
#include "util.h"

extern const char	*duti_version;
int			verbose = 0;

struct roles		rtm[] = {
    { "none",   kLSRolesNone },
    { "viewer", kLSRolesViewer },
    { "editor", kLSRolesEditor },
    { "shell",  kLSRolesShell },
    { "all",    kLSRolesAll },
};

    static void
print_usage( const char *progname )
{
    fprintf( stderr, "usage: " );
    duti_fprint_sanitized( stderr, progname );
    fprintf( stderr, " [ -hvV ] [ -d uti ] [ -l uti ] "
		     "[ -e ext ] [ -u uti ] [ settings_path ]\n" );
    fprintf( stderr, "usage: " );
    duti_fprint_sanitized( stderr, progname );
    fprintf( stderr, " -s bundle_id { uti | url_scheme } [ role ]\n" );
    fprintf( stderr, "usage: " );
    duti_fprint_sanitized( stderr, progname );
    fprintf( stderr, " -x extension\n" );
}

    int
main( int ac, char *av[] )
{
    struct stat		st;
    int			c, err = 0;
    int			set = 0;
    int			fd;
    char		*path = NULL;
    const char		*progname;

    extern int		optind, opterr, optopt;
    extern char		*optarg;

    nroles = ( int )( sizeof( rtm ) / sizeof( rtm[ 0 ] ));
    if ( ac < 0 || av == NULL ) {
	fprintf( stderr, "duti: invalid arguments\n" );
	exit( 1 );
    }
    progname = ( ac > 0 && av[ 0 ] != NULL ) ? av[ 0 ] : "duti";

    /* Suppress libc getopt() diagnostics so argv[0] is never printed raw. */
    opterr = 0;
    while (( c = getopt( ac, av, ":d:e:l:hsu:Vvx:" )) != -1 ) {
	switch ( c ) {
	case 'd':	/* show default handler for UTI */
	    return( uti_handler_show( optarg, 0 ));

	case 'e':	/* UTI declarations for extension */
	    return( duti_utis_for_extension( optarg ));

	case 'h':	/* help */
	    err++;
	    break;

	case ':':	/* missing option argument */
	    duti_fprint_sanitized( stderr, progname );
	    fprintf( stderr, ": option requires an argument -- %c\n",
		    ( optopt >= 0x20 && optopt < 0x7f ) ? optopt : '?' );
	    err++;
	    break;

	case '?':	/* unknown option */
	default:
	    duti_fprint_sanitized( stderr, progname );
	    fprintf( stderr, ": illegal option -- %c\n",
		    ( optopt >= 0x20 && optopt < 0x7f ) ? optopt : '?' );
	    err++;
	    break;

	case 'l':	/* list all handlers for UTI */
	    return( uti_handler_show( optarg, 1 ));

	case 's':	/* set handler */
	    set = 1;
	    break;

	case 'u':	/* UTI declarations */
	    return( duti_utis( optarg ));

	case 'V':	/* version */
	    printf( "%s\n", duti_version );
	    exit( 0 );

	case 'v':	/* verbose */
	    verbose = 1;
	    break;

	case 'x':	/* info for extension */
	    return( duti_default_app_for_extension( optarg ));
	}
    }

    if ( !err ) {
	switch (( ac - optind )) {
	case 0 :	/* read from stdin */
	    if ( set ) {
		err++;
	    }
	    break;

	case 1 :	/* read from file or directory */
	    if ( set ) {
		err++;
	    }
	    path = av[ optind ];
	    break;

	case 2 :	/* set URI handler */
	    if ( set ) {
		return( duti_handler_set( av[ optind ],
			av[ optind + 1 ], NULL ));
	    }
	    err++;
	    break;

	case 3 :	/* set UTI handler */
	    if ( set ) {
		return( duti_handler_set( av[ optind ],
			av[ optind + 1 ], av[ optind + 2 ] ));
	    }
	    err++;
	    break;

	default :	/* error */
	    err++;
	    break;
	}
    }

    if ( err ) {
	print_usage( progname );
	exit( 1 );
    }

    if ( path == NULL ) {
	return( fsethandler( NULL ));
    }

    /*
     * Open path once with O_NONBLOCK | O_CLOEXEC and inspect with fstat()
     * to avoid TOCTOU races and hanging on FIFOs/special files.
     */
    if (( fd = open( path, O_RDONLY | O_NONBLOCK | O_CLOEXEC )) < 0 ) {
	fprintf( stderr, "open " );
	duti_fprint_sanitized( stderr, path );
	fprintf( stderr, ": %s\n", strerror( errno ));
	exit( 2 );
    }

    if ( fstat( fd, &st ) != 0 ) {
	int saved_errno = errno;
	close( fd );
	fprintf( stderr, "fstat " );
	duti_fprint_sanitized( stderr, path );
	fprintf( stderr, ": %s\n", strerror( saved_errno ));
	exit( 2 );
    }

    switch ( st.st_mode & S_IFMT ) {
    case S_IFDIR:	/* directory of settings files */
	if ( duti_clear_nonblock( fd ) != 0 ) {
	    int saved_errno = errno;
	    close( fd );
	    fprintf( stderr, "fcntl " );
	    duti_fprint_sanitized( stderr, path );
	    fprintf( stderr, ": %s\n", strerror( saved_errno ));
	    exit( 2 );
	}
	return( dirsethandler_fd( fd, path ));

    case S_IFREG:	/* settings file or plist */
	if ( duti_clear_nonblock( fd ) != 0 ) {
	    int saved_errno = errno;
	    close( fd );
	    fprintf( stderr, "fcntl " );
	    duti_fprint_sanitized( stderr, path );
	    fprintf( stderr, ": %s\n", strerror( saved_errno ));
	    exit( 2 );
	}
	return( duti_apply_regfile_fd( fd, path ));

    default:
	close( fd );
	duti_fprint_sanitized( stderr, path );
	fprintf( stderr, ": not a supported settings path\n" );
	exit( 1 );
    }
}
