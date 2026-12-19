#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

#include <sys/types.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "handler.h"
#include "plist.h"
#include "util.h"

#define DUTI_MAX_DUMP_DEPTH	64

int			nroles = 5;

static void dump_cf_array( const void *value, void *context );
static void dump_cf_dictionary( const void *key, const void *value, void *context );

    static void
print_tabs( unsigned int depth )
{
    unsigned int	i;

    for ( i = 0; i < depth; i++ ) {
	putchar( '\t' );
    }
}

    static int
is_plist_filename( const char *name )
{
    const char		*base;
    const char		*p;

    if ( name == NULL ) {
	return( 0 );
    }
    base = strrchr( name, '/' );
    base = ( base != NULL ) ? base + 1 : name;

    if (( p = strrchr( base, '.' )) != NULL ) {
	if ( strcmp( p + 1, "plist" ) == 0 ) {
	    return( 1 );
	}
    }

    return( 0 );
}

    static int
cmp_strptr( const void *a, const void *b )
{
    const char * const	*sa = ( const char * const * )a;
    const char * const	*sb = ( const char * const * )b;

    return( strcmp( *sa, *sb ));
}

    int
duti_is_conformant_uti( CFStringRef uti )
{
    if ( uti == NULL || CFGetTypeID( uti ) != CFStringGetTypeID()) {
	return( 0 );
    }

    /*
     * this is gross, but the kUTType CFStringRefs aren't constant, so
     * there's no convenient way to make a simple CFStringRef array (not
     * a CFArrayRef) with the base types we're checking. creating a
     * CFArrayRef with the kUTType CFStringRefs would be worthwhile if
     * we weren't running as a one-shot utility.
     */

    if ( UTTypeConformsTo( uti, kUTTypeItem ) ||
		UTTypeConformsTo( uti, kUTTypeContent ) ||
		UTTypeConformsTo( uti, kUTTypeMessage ) ||
		UTTypeConformsTo( uti, kUTTypeContact ) ||
		UTTypeConformsTo( uti, kUTTypeArchive )) {
	return( 1 );
    }

    return( 0 );
}

    int
set_uti_handler( CFStringRef bid, CFStringRef type, LSRolesMask mask )
{
    OSStatus		rc;
    char		cb[ MAXPATHLEN ];
    char		ct[ MAXPATHLEN ];

    if ( bid == NULL || type == NULL ) {
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( 1 );
    }

    /* get C strings to use in output. CFShow is inadequate. */
    if ( cf2c( bid, cb, sizeof( cb )) != 0 ) {
	/* something reasonable on error */
	strlcpy( cb, "bundle_id", sizeof( cb ));
    }
    if ( cf2c( type, ct, sizeof( ct )) != 0 ) {
	strlcpy( ct, "UTI", sizeof( ct ));
    }

    if ( !duti_is_conformant_uti( type )) {
	duti_fprint_sanitized( stderr, ct );
	fprintf( stderr, " does not conform to any UTI hierarchy\n" );
	return( 1 );
    }

    if ( verbose ) {
	printf( "setting " );
	duti_fprint_sanitized( stdout, cb );
	printf( " as handler for " );
	duti_fprint_sanitized( stdout, ct );
	printf( "\n" );
    }

    rc = LSSetDefaultRoleHandlerForContentType( type, mask, bid );
    if ( rc != noErr ) {
	fprintf( stderr, "failed to set " );
	duti_fprint_sanitized( stderr, cb );
	fprintf( stderr, " as handler for " );
	duti_fprint_sanitized( stderr, ct );
	fprintf( stderr, " (error %d)\n", ( int )rc );
    }

    return(( int )rc );
}

    int
set_url_handler( CFStringRef bid, CFStringRef url_scheme )
{
    OSStatus		rc;
    char		cb[ MAXPATHLEN ];
    char		cu[ MAXPATHLEN ];

    if ( bid == NULL || url_scheme == NULL ) {
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( 1 );
    }

    if ( cf2c( bid, cb, sizeof( cb )) != 0 ) {
	strlcpy( cb, "bundle_id", sizeof( cb ));
    }
    if ( cf2c( url_scheme, cu, sizeof( cu )) != 0 ) {
	strlcpy( cu, "url_scheme", sizeof( cu ));
    }

    if ( verbose ) {
	printf( "setting " );
	duti_fprint_sanitized( stdout, cb );
	printf( " as handler for " );
	duti_fprint_sanitized( stdout, cu );
	printf( ":// URLs\n" );
    }

    rc = LSSetDefaultHandlerForURLScheme( url_scheme, bid );
    if ( rc != noErr ) {
	fprintf( stderr, "failed to set " );
	duti_fprint_sanitized( stderr, cb );
	fprintf( stderr, " as handler for " );
	duti_fprint_sanitized( stderr, cu );
	fprintf( stderr, ":// (error %d)\n", ( int )rc );
    }

    return(( int )rc );
}

    static int
fsethandler_stream( FILE *f, int close_stream )
{
    char	line[ MAXPATHLEN * 2 ];
    char	*p, *handler, *type, *role;
    char	**lineav = NULL;
    int		linenum = 0, rc = 0;
    int		rstatus, htype;

    for (;;) {
	rstatus = duti_readline( f, line, sizeof( line ));
	if ( rstatus == DUTI_READLINE_EOF ) {
	    break;
	}
	linenum++;

	if ( rstatus == DUTI_READLINE_TOO_LONG ) {
	    fprintf( stderr, "line %d: line too long\n", linenum );
	    rc = 2;
	    break;
	}
	if ( rstatus == DUTI_READLINE_NUL_BYTE ) {
	    fprintf( stderr, "line %d: embedded NUL byte not allowed\n",
		    linenum );
	    rc = 2;
	    break;
	}
	if ( rstatus != DUTI_READLINE_OK ) {
	    perror( "read" );
	    rc = 2;
	    break;
	}

	/* skip leading whitespace, blanks, and comments */
	p = line;
	while ( *p != '\0' && isspace(( unsigned char )*p )) {
	    p++;
	}
	if ( *p == '\0' || *p == '#' ) {
	    continue;
	}

	htype = parseline( p, &lineav );
	switch ( htype ) {
	case DUTI_TYPE_UTI_HANDLER:
	    handler = lineav[ 0 ];
	    type = lineav[ 1 ];
	    role = lineav[ 2 ];
	    break;

	case DUTI_TYPE_URL_HANDLER:
	    handler = lineav[ 0 ];
	    type = lineav[ 1 ];
	    role = NULL;
	    break;

	default:
	    fprintf( stderr, "line %d: parsing failed\n", linenum );
	    rc = 1;
	    continue;
	}

	if ( duti_handler_set( handler, type, role ) != 0 ) {
	    rc = 1;
	}
    }

    if ( close_stream ) {
	if ( fclose( f ) != 0 ) {
	    perror( "fclose" );
	    if ( rc == 0 ) {
		rc = 1;
	    }
	}
    }

    return( rc );
}

    int
fsethandler_fd( int fd, const char *spath )
{
    FILE	*f;

    if ( fd < 0 ) {
	fprintf( stderr, "%s: invalid file descriptor\n", __func__ );
	return( 1 );
    }

    if (( f = fdopen( fd, "r" )) == NULL ) {
	int saved_errno = errno;
	close( fd );
	fprintf( stderr, "fdopen " );
	duti_fprint_sanitized( stderr, ( spath != NULL ) ? spath : "(fd)" );
	fprintf( stderr, ": %s\n", strerror( saved_errno ));
	return( 1 );
    }

    return( fsethandler_stream( f, 1 ));
}

    int
fsethandler( char *spath )
{
    int		fd;

    if ( spath == NULL ) {
	return( fsethandler_stream( stdin, 0 ));
    }

    if (( fd = duti_open_regular_file( AT_FDCWD, spath )) < 0 ) {
	fprintf( stderr, "open " );
	duti_fprint_sanitized( stderr, spath );
	fprintf( stderr, ": %s\n", strerror( errno ));
	return( 1 );
    }

    return( fsethandler_fd( fd, spath ));
}

    static int
psethandler_apply( CFDictionaryRef plist, const char *spath )
{
    CFTypeRef		raw_dharray;
    CFArrayRef		dharray;
    CFTypeRef		raw_entry;
    CFDictionaryRef	dhentry;
    CFTypeRef		raw_bid, raw_uti, raw_role, raw_url_scheme;
    CFStringRef		bid, uti, role, url_scheme;
    CFIndex		count, index;

    int			rc = 0;
    int			htype = DUTI_TYPE_UTI_HANDLER;
    char		handler[ MAXPATHLEN ], type[ MAXPATHLEN ];
    char		crole[ 255 ];

    if (( raw_dharray = CFDictionaryGetValue( plist,
			DUTI_KEY_SETTINGS )) == NULL ) {
	duti_fprint_sanitized( stderr, spath );
	fprintf( stderr, " is missing the settings array\n" );
	return( 1 );
    }

    if ( CFGetTypeID( raw_dharray ) != CFArrayGetTypeID()) {
	duti_fprint_sanitized( stderr, spath );
	fprintf( stderr, ": DUTISettings must be an array\n" );
	return( 1 );
    }
    dharray = ( CFArrayRef )raw_dharray;

    count = CFArrayGetCount( dharray );
    for ( index = 0; index < count; index++ ) {
	raw_entry = CFArrayGetValueAtIndex( dharray, index );
	if ( raw_entry == NULL ||
		CFGetTypeID( raw_entry ) != CFDictionaryGetTypeID()) {
	    fprintf( stderr, "Entry %ld is not a dictionary\n", ( long )index );
	    rc = 1;
	    continue;
	}
	dhentry = ( CFDictionaryRef )raw_entry;

	if (( raw_bid = CFDictionaryGetValue( dhentry,
			DUTI_KEY_BUNDLEID )) == NULL ||
		CFGetTypeID( raw_bid ) != CFStringGetTypeID()) {
	    fprintf( stderr, "Entry %ld missing or invalid bundle ID\n",
		    ( long )index );
	    rc = 1;
	    continue;
	}
	bid = ( CFStringRef )raw_bid;

	uti = NULL;
	role = NULL;
	url_scheme = NULL;

	if (( raw_url_scheme = CFDictionaryGetValue( dhentry,
				DUTI_KEY_URLSCHEME )) != NULL ) {
	    if ( CFGetTypeID( raw_url_scheme ) != CFStringGetTypeID()) {
		fprintf( stderr, "Entry %ld has invalid URL scheme\n",
			( long )index );
		rc = 1;
		continue;
	    }
	    url_scheme = ( CFStringRef )raw_url_scheme;
	    htype = DUTI_TYPE_URL_HANDLER;
	} else if (( raw_uti = CFDictionaryGetValue( dhentry,
				DUTI_KEY_UTI )) != NULL ) {
	    if ( CFGetTypeID( raw_uti ) != CFStringGetTypeID()) {
		fprintf( stderr, "Entry %ld has invalid UTI\n",
			( long )index );
		rc = 1;
		continue;
	    }
	    if (( raw_role = CFDictionaryGetValue( dhentry,
				DUTI_KEY_ROLE )) == NULL ||
		    CFGetTypeID( raw_role ) != CFStringGetTypeID()) {
		fprintf( stderr, "Entry %ld missing or invalid role\n",
			( long )index );
		rc = 1;
		continue;
	    }
	    uti = ( CFStringRef )raw_uti;
	    role = ( CFStringRef )raw_role;
	    htype = DUTI_TYPE_UTI_HANDLER;
	} else {
	    fprintf( stderr, "Entry %ld invalid\n", ( long )index );
	    rc = 1;
	    continue;
	}

	if ( htype == DUTI_TYPE_UTI_HANDLER ) {
	    if ( cf2c( bid, handler, sizeof( handler )) != 0 ) {
		rc = 1;
		continue;
	    }
	    if ( cf2c( uti, type, sizeof( type )) != 0 ) {
		rc = 1;
		continue;
	    }
	    if ( cf2c( role, crole, sizeof( crole )) != 0 ) {
		rc = 1;
		continue;
	    }
	    if ( duti_handler_set( handler, type, crole ) != 0 ) {
		rc = 1;
	    }
	} else if ( htype == DUTI_TYPE_URL_HANDLER ) {
	    if ( cf2c( bid, handler, sizeof( handler )) != 0 ) {
		rc = 1;
		continue;
	    }
	    if ( cf2c( url_scheme, type, sizeof( type )) != 0 ) {
		rc = 1;
		continue;
	    }
	    if ( duti_handler_set( handler, type, NULL ) != 0 ) {
		rc = 1;
	    }
	}
    }

    return( rc );
}

    int
psethandler_fd( int fd, const char *spath )
{
    CFDictionaryRef	plist = NULL;
    int			rc;

    if ( fd < 0 || spath == NULL ) {
	if ( fd >= 0 ) {
	    close( fd );
	}
	fprintf( stderr, "%s: invalid argument supplied\n", __func__ );
	return( 1 );
    }

    if ( read_plist_fd( fd, spath, &plist ) != 0 ) {
	close( fd );
	fprintf( stderr, "%s: failed to read plist\n", __func__ );
	return( 1 );
    }
    close( fd );

    if ( plist == NULL ) {
	fprintf( stderr, "%s: Invalid plist\n", __func__ );
	return( 1 );
    }

    rc = psethandler_apply( plist, spath );
    CFRelease( plist );

    return( rc );
}

    int
psethandler( char *spath )
{
    int			fd;

    if ( spath == NULL ) {
	fprintf( stderr, "%s: invalid argument supplied\n", __func__ );
	return( 1 );
    }

    if (( fd = duti_open_regular_file( AT_FDCWD, spath )) < 0 ) {
	fprintf( stderr, "open " );
	duti_fprint_sanitized( stderr, spath );
	fprintf( stderr, ": %s\n", strerror( errno ));
	return( 1 );
    }

    return( psethandler_fd( fd, spath ));
}

    int
duti_apply_regfile_fd( int fd, const char *spath )
{
    if ( is_plist_filename( spath )) {
	return( psethandler_fd( fd, spath ));
    }
    return( fsethandler_fd( fd, spath ));
}

    int
dirsethandler_fd( int dfd, const char *dirpath )
{
    DIR			*d = NULL;
    struct dirent	*de;
    struct stat		st;
    char		**names = NULL;
    size_t		nentries = 0, cap = 0, i;
    char		path[ MAXPATHLEN ];
    int			rc = 0;
    int			dir_fd;

    if ( dfd < 0 || dirpath == NULL ) {
	if ( dfd >= 0 ) {
	    close( dfd );
	}
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( 2 );
    }

    if (( d = fdopendir( dfd )) == NULL ) {
	int saved_errno = errno;
	close( dfd );
	fprintf( stderr, "fdopendir " );
	duti_fprint_sanitized( stderr, dirpath );
	fprintf( stderr, ": %s\n", strerror( saved_errno ));
	return( 2 );
    }

    dir_fd = dirfd( d );
    if ( dir_fd < 0 ) {
	fprintf( stderr, "dirfd failed: %s\n", strerror( errno ));
	closedir( d );
	return( 2 );
    }

    while (( de = readdir( d )) != NULL ) {
	char		*dupname;

	if ( de->d_name[ 0 ] == '.' ) {
	    continue;
	}

	/* skip anything that isn't a file or does not resolve to a file. */
	if ( fstatat( dir_fd, de->d_name, &st, 0 ) != 0 ) {
	    fprintf( stderr, "stat " );
	    duti_fprint_sanitized( stderr, dirpath );
	    fprintf( stderr, "/" );
	    duti_fprint_sanitized( stderr, de->d_name );
	    fprintf( stderr, ": %s\n", strerror( errno ));
	    continue;
	}
	if ( !S_ISREG( st.st_mode )) {
	    continue;
	}

	if ( nentries == cap ) {
	    size_t	newcap = ( cap == 0 ) ? 16 : cap * 2;
	    char	**newnames;

	    if ( newcap < cap || newcap > SIZE_MAX / sizeof( char * )) {
		fprintf( stderr, "%s: too many directory entries\n", __func__ );
		rc = 2;
		goto dir_cleanup;
	    }
	    if (( newnames = ( char ** )realloc( names,
		    newcap * sizeof( char * ))) == NULL ) {
		perror( "realloc" );
		rc = 2;
		goto dir_cleanup;
	    }
	    names = newnames;
	    cap = newcap;
	}

	if (( dupname = strdup( de->d_name )) == NULL ) {
	    perror( "strdup" );
	    rc = 2;
	    goto dir_cleanup;
	}
	names[ nentries++ ] = dupname;
    }

    /*
     * Sort entries in lexical order so the admin can dictate in what order
     * they'll be processed, allowing handler precedence.
     */
    if ( nentries > 1 ) {
	qsort( names, nentries, sizeof( char * ), cmp_strptr );
    }

    for ( i = 0; i < nentries; i++ ) {
	int		n, efd;

	n = snprintf( path, sizeof( path ), "%s/%s", dirpath, names[ i ] );
	if ( n < 0 || ( size_t )n >= sizeof( path )) {
	    duti_fprint_sanitized( stderr, dirpath );
	    fprintf( stderr, "/" );
	    duti_fprint_sanitized( stderr, names[ i ] );
	    fprintf( stderr, ": path too long\n" );
	    rc = 1;
	    continue;
	}

	if (( efd = duti_open_regular_file( dir_fd, names[ i ] )) < 0 ) {
	    fprintf( stderr, "open " );
	    duti_fprint_sanitized( stderr, path );
	    fprintf( stderr, ": %s\n", strerror( errno ));
	    rc = 1;
	    continue;
	}

	if ( verbose ) {
	    printf( "Applying settings from " );
	    duti_fprint_sanitized( stdout, path );
	    printf( "\n" );
	}

	if ( duti_apply_regfile_fd( efd, path ) != 0 ) {
	    rc = 1;
	}
    }

dir_cleanup:
    for ( i = 0; i < nentries; i++ ) {
	free( names[ i ] );
    }
    free( names );

    if ( closedir( d ) != 0 ) {
	fprintf( stderr, "closedir: %s\n", strerror( errno ));
	if ( rc == 0 ) {
	    rc = 1;
	}
    }

    return( rc );
}

    int
uti_handler_show( char *uti, int showall )
{
    CFArrayRef		cfhandlers = NULL;
    CFStringRef		cfuti = NULL;
    CFStringRef		cfhandler = NULL;
    char		dh[ MAXPATHLEN ];
    int			rc = 0;
    CFIndex		count, i;

    if ( !duti_is_valid_type_arg( uti )) {
	fprintf( stderr, "Invalid UTI.\n" );
	return( 2 );
    }

    if ( c2cf( uti, &cfuti ) != 0 ) {
	return( 2 );
    }

    if ( showall ) {
	if (( cfhandlers = LSCopyAllRoleHandlersForContentType(
				cfuti, kLSRolesAll )) == NULL ) {
	    if (( cfhandlers = LSCopyAllHandlersForURLScheme(
					cfuti )) == NULL ) {
		duti_fprint_sanitized( stderr, uti );
		fprintf( stderr, ": no handlers\n" );
		rc = 1;
		goto uti_show_done;
	    }
	}

	if ( verbose ) {
	    printf( "All handlers for " );
	    duti_fprint_sanitized( stdout, uti );
	    printf( ":\n" );
	}

	count = CFArrayGetCount( cfhandlers );
	for ( i = 0; i < count; i++ ) {
	    CFStringRef entry = ( CFStringRef )CFArrayGetValueAtIndex(
				cfhandlers, i );
	    if ( cf2c( entry, dh, sizeof( dh )) != 0 ) {
		rc = 2;
		continue;
	    }
	    duti_fprint_sanitized( stdout, dh );
	    putchar( '\n' );
	    memset( dh, 0, sizeof( dh ));
	}
    } else {
	if (( cfhandler = LSCopyDefaultRoleHandlerForContentType(
				cfuti, kLSRolesAll )) == NULL ) {
	    if (( cfhandler = LSCopyDefaultHandlerForURLScheme(
					cfuti )) == NULL ) {
		duti_fprint_sanitized( stderr, uti );
		fprintf( stderr, ": no default handler\n" );
		rc = 1;
		goto uti_show_done;
	    }
	}

	if ( cf2c( cfhandler, dh, sizeof( dh )) != 0 ) {
	    rc = 2;
	    goto uti_show_done;
	}

	if ( verbose ) {
	    printf( "Default handler for " );
	    duti_fprint_sanitized( stdout, uti );
	    printf( ": " );
	}
	duti_fprint_sanitized( stdout, dh );
	putchar( '\n' );
    }

uti_show_done:
    if ( cfhandlers ) {
	CFRelease( cfhandlers );
    }
    if ( cfuti ) {
	CFRelease( cfuti );
    }
    if ( cfhandler ) {
	CFRelease( cfhandler );
    }

    return( rc );
}

    int
duti_handler_set( char *bid, char *type, char *role )
{
    CFStringRef		cf_bid = NULL;
    CFStringRef		cf_type = NULL;
    CFStringRef		tagClass = NULL, preferredUTI = NULL;
    int			rc = 0;
    int			i = 0;

    if ( !duti_is_valid_bundle_id( bid )) {
	fprintf( stderr, "invalid bundle identifier\n" );
	return( 2 );
    }

    if ( role != NULL ) {
	if ( !duti_is_valid_type_arg( type )) {
	    fprintf( stderr, "invalid type identifier\n" );
	    return( 2 );
	}
	for ( i = 0; i < nroles; i++ ) {
	    if ( strcasecmp( role, rtm[ i ].r_role ) == 0 ) {
		break;
	    }
	}
	if ( i >= nroles ) {
	    fprintf( stderr, "role \"" );
	    duti_fprint_sanitized( stderr, role );
	    fprintf( stderr, "\" unrecognized\n" );
	    return( 2 );
	}
    } else {
	if ( !duti_is_valid_url_scheme( type )) {
	    fprintf( stderr, "invalid URL scheme\n" );
	    return( 2 );
	}
    }

    if ( role != NULL ) {
	if ( *type == '.' ) {
	    type++;
	    if ( *type == '\0' ) {
		fprintf( stderr, "duti_handler_set: invalid empty type\n" );
		rc = 2;
		goto duti_set_cleanup;
	    }
	    tagClass = kUTTagClassFilenameExtension;
	} else {
	    if ( strchr( type, '/' ) != NULL ) {
		tagClass = kUTTagClassMIMEType;
	    } else if ( strchr( type, '.' ) == NULL ) {
		tagClass = kUTTagClassFilenameExtension;
	    }
	}
	if ( tagClass != NULL ) {
	    /*
	     * if no UTI defined for the extension, the system creates a
	     * dynamic local UTI with a "dyn." prefix & an encoded value.
	     */
	    if ( c2cf( type, &cf_type ) != 0 ) {
		rc = 2;
		goto duti_set_cleanup;
	    }

	    preferredUTI = UTTypeCreatePreferredIdentifierForTag(
				tagClass, cf_type, kUTTypeContent );
	    CFRelease( cf_type );
	    cf_type = NULL;

	    if ( preferredUTI == NULL ) {
		fprintf( stderr, "failed to create preferred "
				 "identifier for type " );
		duti_fprint_sanitized( stderr, type );
		fprintf( stderr, "\n" );
		rc = 2;
		goto duti_set_cleanup;
	    }

	    /*
	     * If the OS could not find a registered UTI for the given
	     * extension or MIME type it synthesises a dynamic UTI with a
	     * "dyn." prefix.  Launch Services refuses to register a default
	     * handler for dynamic UTIs (returning paramErr / -50), so bail
	     * out early with a meaningful message
	     */
	    if ( CFStringHasPrefix( preferredUTI,
				    CFSTR( "dyn." ))) {
		char cdyn[ MAXPATHLEN ];
		if ( cf2c( preferredUTI, cdyn, sizeof( cdyn )) != 0 ) {
		    strlcpy( cdyn, "dyn.*", sizeof( cdyn ));
		}
		fprintf( stderr, "no registered UTI for type \"" );
		duti_fprint_sanitized( stderr, type );
		fprintf( stderr, "\" (resolved to dynamic UTI " );
		duti_fprint_sanitized( stderr, cdyn );
		fprintf( stderr, "); cannot set handler\n" );
		rc = 2;
		goto duti_set_cleanup;
	    }
	}
    }
    if ( c2cf( bid, &cf_bid ) != 0 ) {
	rc = 2;
	goto duti_set_cleanup;
    }
    if ( preferredUTI != NULL ) {
	if (( cf_type = CFStringCreateCopy( kCFAllocatorDefault,
			    preferredUTI )) == NULL ) {
	    fprintf( stderr, "failed to copy preferred UTI\n" );
	    rc = 2;
	    goto duti_set_cleanup;
	}
    } else {
	if ( c2cf( type, &cf_type ) != 0 ) {
	    rc = 1;
	    goto duti_set_cleanup;
	}
    }

    if ( role != NULL ) {
	/* set UTI handler */
	if (( rc = set_uti_handler( cf_bid, cf_type,
					rtm[ i ].r_mask )) != 0 ) {
	    rc = 2;
	}
    } else {
	/* set URL scheme handler */
	if (( rc = set_url_handler( cf_bid, cf_type )) != 0 ) {
	    rc = 2;
	}
    }

duti_set_cleanup:
    if ( cf_bid != NULL ) {
	CFRelease( cf_bid );
    }
    if ( cf_type != NULL ) {
	CFRelease( cf_type );
    }
    if ( preferredUTI != NULL ) {
	CFRelease( preferredUTI );
    }

    return( rc );
}

/*
 * print default app info for a given extension. based on
 * public domain source posted on the heliumfoot.com blog
 * by Keith Alperin.
 *
 * http://www.heliumfoot.com/blog/77
 */
    int
duti_default_app_for_extension( char *ext )
{
    CFDictionaryRef	cf_info_dict = NULL;
    CFStringRef		cf_ext = NULL;
    CFTypeRef		raw_bundle_id = NULL;
    CFStringRef		cf_app_bundle_id = NULL;
    CFStringRef		cf_app_name = NULL;
    CFURLRef		cf_app_url = NULL;
    OSStatus		err;
    char		*rext;
    char		tmp[ MAXPATHLEN ];
    int			rc = 2;

    if ( !duti_is_valid_type_arg( ext )) {
	fprintf( stderr, "invalid extension\n" );
	return( rc );
    }

    if (( rext = strrchr( ext, '.' )) == NULL ) {
	rext = ext;
    } else {
	rext++;
	if ( *rext == '\0' ) {
	    fprintf( stderr, "no extension provided\n" );
	    return( rc );
	}
    }
    if ( c2cf( rext, &cf_ext ) != 0 ) {
	return( rc );
    }

    err = LSGetApplicationForInfo( kLSUnknownType, kLSUnknownCreator, cf_ext,
					kLSRolesAll, NULL, &cf_app_url );
    if ( err != noErr || cf_app_url == NULL ) {
	fprintf( stderr, "Failed to get default application for "
			 "extension \'" );
	duti_fprint_sanitized( stderr, rext );
	fprintf( stderr, "\'\n" );
	goto duti_extension_cleanup;
    }

    err = LSCopyDisplayNameForURL( cf_app_url, &cf_app_name );
    if ( err != noErr || cf_app_name == NULL ) {
	fprintf( stderr, "Failed to get display name\n" );
	goto duti_extension_cleanup;
    }
    if ( cf2c( cf_app_name, tmp, sizeof( tmp )) != 0 ) {
	goto duti_extension_cleanup;
    }
    duti_fprint_sanitized( stdout, tmp );
    putchar( '\n' );

    if ( cfurl2path( cf_app_url, tmp, sizeof( tmp )) != 0 ) {
	goto duti_extension_cleanup;
    }
    duti_fprint_sanitized( stdout, tmp );
    putchar( '\n' );

    cf_info_dict = CFBundleCopyInfoDictionaryInDirectory( cf_app_url );
    if ( cf_info_dict == NULL ) {
	fprintf( stderr, "Failed to copy info dictionary from " );
	duti_fprint_sanitized( stderr, tmp );
	fprintf( stderr, "\n" );
	goto duti_extension_cleanup;
    }

    raw_bundle_id = CFDictionaryGetValue( cf_info_dict,
					  kCFBundleIdentifierKey );
    if ( raw_bundle_id == NULL ||
	    CFGetTypeID( raw_bundle_id ) != CFStringGetTypeID()) {
	fprintf( stderr, "Failed to get bundle identifier for " );
	duti_fprint_sanitized( stderr, tmp );
	fprintf( stderr, "\n" );
	goto duti_extension_cleanup;
    }
    cf_app_bundle_id = ( CFStringRef )raw_bundle_id;

    if ( cf2c( cf_app_bundle_id, tmp, sizeof( tmp )) != 0 ) {
	goto duti_extension_cleanup;
    }
    duti_fprint_sanitized( stdout, tmp );
    putchar( '\n' );

    /* success */
    rc = 0;

duti_extension_cleanup:
    if ( cf_ext != NULL ) {
	CFRelease( cf_ext );
    }
    if ( cf_app_url != NULL ) {
	CFRelease( cf_app_url );
    }
    if ( cf_info_dict != NULL ) {
	CFRelease( cf_info_dict );
    }
    if ( cf_app_name != NULL ) {
	CFRelease( cf_app_name );
    }

    return( rc );
}

    int
duti_utis( char *uti )
{
    CFStringRef		cf_uti_identifier = NULL;
    CFStringRef		cf_uti_description = NULL;
    CFDictionaryRef	cf_uti_declaration = NULL;
    char		tmp[ MAXPATHLEN ];
    int			rc = 2;

    if ( !duti_is_valid_type_arg( uti )) {
	fprintf( stderr, "Invalid UTI.\n" );
	return( rc );
    }

    if ( c2cf( uti, &cf_uti_identifier ) != 0 ) {
	return( rc );
    }

    cf_uti_description = UTTypeCopyDescription( cf_uti_identifier );
    cf_uti_declaration = UTTypeCopyDeclaration( cf_uti_identifier );

    if ( cf_uti_description == NULL && cf_uti_declaration == NULL ) {
	duti_fprint_sanitized( stderr, uti );
	fprintf( stderr, ": no UTI information found\n" );
	rc = 1;
	goto duti_utis_cleanup;
    }

    if ( cf_uti_description != NULL ) {
	if ( cf2c( cf_uti_description, tmp, sizeof( tmp )) != 0 ) {
	    goto duti_utis_cleanup;
	}
	printf( "description: " );
	duti_fprint_sanitized( stdout, tmp );
	putchar( '\n' );
    }

    if ( cf_uti_declaration != NULL &&
	    CFGetTypeID( cf_uti_declaration ) == CFDictionaryGetTypeID()) {
	printf( "declaration: {\n" );
	CFDictionaryApplyFunction( cf_uti_declaration, dump_cf_dictionary,
		( void * )( uintptr_t )1 );
	printf( "}\n" );
    }

    /* success */
    rc = 0;

duti_utis_cleanup:
    if ( cf_uti_identifier != NULL ) {
	CFRelease( cf_uti_identifier );
    }
    if ( cf_uti_description != NULL ) {
	CFRelease( cf_uti_description );
    }
    if ( cf_uti_declaration != NULL ) {
	CFRelease( cf_uti_declaration );
    }

    return( rc );
}

    int
duti_utis_for_extension( char *ext )
{
    CFStringRef		cf_ext = NULL;
    CFArrayRef		cf_array = NULL;
    CFStringRef		cf_uti_description = NULL;
    CFDictionaryRef	cf_uti_declaration = NULL;
    CFIndex		index;
    CFIndex		count;
    char		*rext;
    char		tmp[ MAXPATHLEN ];
    int			rc = 2;

    if ( !duti_is_valid_type_arg( ext )) {
	fprintf( stderr, "invalid extension\n" );
	return( rc );
    }

    if (( rext = strrchr( ext, '.' )) == NULL ) {
	rext = ext;
    } else {
	rext++;
	if ( *rext == '\0' ) {
	    fprintf( stderr, "no extension provided\n" );
	    return( rc );
	}
    }
    if ( c2cf( rext, &cf_ext ) != 0 ) {
	return( rc );
    }

    cf_array = UTTypeCreateAllIdentifiersForTag(
		kUTTagClassFilenameExtension, cf_ext, NULL );
    if ( cf_array == NULL || CFGetTypeID( cf_array ) != CFArrayGetTypeID()) {
	fprintf( stderr, "No UTIs found for extension \'" );
	duti_fprint_sanitized( stderr, rext );
	fprintf( stderr, "\'\n" );
	rc = 1;
	goto duti_utis_cleanup;
    }

    count = CFArrayGetCount( cf_array );
    for ( index = 0; index < count; index++ ) {
	CFTypeRef raw_id = CFArrayGetValueAtIndex( cf_array, index );
	CFStringRef cf_uti_identifier;

	if ( raw_id == NULL || CFGetTypeID( raw_id ) != CFStringGetTypeID()) {
	    continue;
	}
	cf_uti_identifier = ( CFStringRef )raw_id;

	if ( cf2c( cf_uti_identifier, tmp, sizeof( tmp )) != 0 ) {
	    goto duti_utis_cleanup;
	}
	printf( "identifier: " );
	duti_fprint_sanitized( stdout, tmp );
	putchar( '\n' );

	cf_uti_description = UTTypeCopyDescription( cf_uti_identifier );
	if ( cf_uti_description != NULL ) {
	    if ( cf2c( cf_uti_description, tmp, sizeof( tmp )) != 0 ) {
		goto duti_utis_cleanup;
	    }
	    CFRelease( cf_uti_description );
	    cf_uti_description = NULL;
	    printf( "description: " );
	    duti_fprint_sanitized( stdout, tmp );
	    putchar( '\n' );
	}

	cf_uti_declaration = UTTypeCopyDeclaration( cf_uti_identifier );
	if ( cf_uti_declaration != NULL &&
		CFGetTypeID( cf_uti_declaration ) == CFDictionaryGetTypeID()) {
	    printf( "declaration: {\n" );
	    CFDictionaryApplyFunction( cf_uti_declaration, dump_cf_dictionary,
		    ( void * )( uintptr_t )1 );
	    printf( "}\n" );
	}
	if ( cf_uti_declaration != NULL ) {
	    CFRelease( cf_uti_declaration );
	    cf_uti_declaration = NULL;
	}
    }

    /* success */
    rc = 0;

duti_utis_cleanup:
    if ( cf_ext != NULL ) {
	CFRelease( cf_ext );
    }
    if ( cf_array != NULL ) {
	CFRelease( cf_array );
    }
    if ( cf_uti_description != NULL ) {
	CFRelease( cf_uti_description );
    }
    if ( cf_uti_declaration != NULL ) {
	CFRelease( cf_uti_declaration );
    }

    return( rc );
}

    static void
dump_cf_value( const void *value, unsigned int depth, int is_dict_value )
{
    CFTypeID		typeID;
    char		tmp[ MAXPATHLEN ];

    if ( depth > DUTI_MAX_DUMP_DEPTH ) {
	if ( !is_dict_value ) {
	    print_tabs( DUTI_MAX_DUMP_DEPTH );
	}
	printf( "<max nesting depth exceeded>\n" );
	return;
    }

    if ( value == NULL ) {
	if ( !is_dict_value ) {
	    print_tabs( depth );
	}
	printf( "(null)\n" );
	return;
    }

    typeID = CFGetTypeID( value );
    if ( typeID == CFStringGetTypeID()) {
	if ( cf2c(( CFStringRef )value, tmp, sizeof( tmp )) != 0 ) {
	    if ( is_dict_value ) {
		printf( "<unconvertible string>\n" );
	    }
	    return;
	}
	if ( !is_dict_value ) {
	    print_tabs( depth );
	}
	duti_fprint_sanitized( stdout, tmp );
	putchar( '\n' );
    } else if ( typeID == CFArrayGetTypeID()) {
	if ( depth >= DUTI_MAX_DUMP_DEPTH ) {
	    if ( !is_dict_value ) {
		print_tabs( depth );
	    }
	    printf( "<max nesting depth exceeded>\n" );
	    return;
	}
	if ( !is_dict_value ) {
	    print_tabs( depth );
	}
	printf( "[\n" );
	CFArrayApplyFunction(( CFArrayRef )value,
		CFRangeMake( 0, CFArrayGetCount(( CFArrayRef )value )),
		dump_cf_array, ( void * )( uintptr_t )( depth + 1 ));
	print_tabs( depth );
	printf( "]\n" );
    } else if ( typeID == CFDictionaryGetTypeID()) {
	if ( depth >= DUTI_MAX_DUMP_DEPTH ) {
	    if ( !is_dict_value ) {
		print_tabs( depth );
	    }
	    printf( "<max nesting depth exceeded>\n" );
	    return;
	}
	if ( !is_dict_value ) {
	    print_tabs( depth );
	}
	printf( "{\n" );
	CFDictionaryApplyFunction(( CFDictionaryRef )value, dump_cf_dictionary,
		( void * )( uintptr_t )( depth + 1 ));
	print_tabs( depth );
	printf( "}\n" );
    } else {
	if ( !is_dict_value ) {
	    print_tabs( depth );
	    printf( "unhandled value\n" );
	} else {
	    printf( "unhandled key\n" );
	}
    }
}

    static void
dump_cf_array( const void *value, void *context )
{
    dump_cf_value( value, ( unsigned int )( uintptr_t )context, 0 );
}

    static void
dump_cf_dictionary( const void *key, const void *value, void *context )
{
    char		tmp[ MAXPATHLEN ];
    unsigned int	depth = ( unsigned int )( uintptr_t )context;

    if ( depth > DUTI_MAX_DUMP_DEPTH ) {
	print_tabs( DUTI_MAX_DUMP_DEPTH );
	printf( "<max nesting depth exceeded>\n" );
	return;
    }

    if ( key == NULL || CFGetTypeID( key ) != CFStringGetTypeID()) {
	return;
    }
    if ( cf2c(( CFStringRef )key, tmp, sizeof( tmp )) != 0 ) {
	return;
    }
    print_tabs( depth );
    duti_fprint_sanitized( stdout, tmp );
    printf( " = " );

    dump_cf_value( value, depth, 1 );
}

    int
dirsethandler( char *dirpath )
{
    int			dfd;

    if ( dirpath == NULL ) {
	return( 2 );
    }
    if (( dfd = open( dirpath, O_RDONLY | O_DIRECTORY | O_CLOEXEC )) < 0 ) {
	fprintf( stderr, "opendir %s: %s\n", dirpath, strerror( errno ));
	return( 2 );
    }
    return( dirsethandler_fd( dfd, dirpath ));
}
