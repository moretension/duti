#include <CoreFoundation/CoreFoundation.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "plist.h"
#include "util.h"

    int
read_plist_fd( int fd, const char *plpath, CFDictionaryRef *dr )
{
    CFDataRef		cfdata = NULL;
    CFPropertyListRef	cfplist = NULL;
    CFPropertyListFormat fmt = kCFPropertyListXMLFormat_v1_0;
    CFErrorRef		cferr = NULL;
    struct stat		st;
    unsigned char	*buf = NULL;
    size_t		cap = 0;
    size_t		total = 0;
    ssize_t		nread;
    int			rc = -1;

    if ( fd < 0 || plpath == NULL || dr == NULL ) {
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( -1 );
    }

    *dr = NULL;

    if ( fstat( fd, &st ) != 0 ) {
	fprintf( stderr, "%s: fstat failed: %s\n", __func__, strerror( errno ));
	return( -1 );
    }

    if ( !S_ISREG( st.st_mode )) {
	fprintf( stderr, "%s: not a regular file\n", __func__ );
	return( -1 );
    }

    if ( st.st_size < 0 || ( uint64_t )st.st_size > DUTI_MAX_PLIST_SIZE ) {
	fprintf( stderr, "%s: plist exceeds maximum allowed size (%d bytes)\n",
		__func__, DUTI_MAX_PLIST_SIZE );
	return( -1 );
    }

    cap = ( st.st_size > 0 ) ? ( size_t )st.st_size : 4096;
    if ( cap > DUTI_MAX_PLIST_SIZE ) {
	cap = DUTI_MAX_PLIST_SIZE;
    }

    if (( buf = ( unsigned char * )malloc( cap )) == NULL ) {
	perror( "malloc" );
	return( -1 );
    }

    for (;;) {
	if ( total == cap ) {
	    unsigned char	*newbuf;
	    size_t		newcap;

	    if ( cap >= DUTI_MAX_PLIST_SIZE ) {
		unsigned char	extra;
		do {
		    nread = read( fd, &extra, 1 );
		} while ( nread < 0 && errno == EINTR );
		if ( nread > 0 ) {
		    fprintf( stderr, "%s: plist exceeds maximum allowed size\n",
			    __func__ );
		    goto cleanup;
		}
		if ( nread < 0 ) {
		    fprintf( stderr, "%s: read failed: %s\n",
			    __func__, strerror( errno ));
		    goto cleanup;
		}
		break;
	    }

	    newcap = ( cap > DUTI_MAX_PLIST_SIZE / 2 ) ?
		    DUTI_MAX_PLIST_SIZE : cap * 2;
	    if (( newbuf = ( unsigned char * )realloc( buf, newcap )) == NULL ) {
		perror( "realloc" );
		goto cleanup;
	    }
	    buf = newbuf;
	    cap = newcap;
	}

	do {
	    nread = read( fd, buf + total, cap - total );
	} while ( nread < 0 && errno == EINTR );

	if ( nread < 0 ) {
	    fprintf( stderr, "%s: read failed: %s\n",
		    __func__, strerror( errno ));
	    goto cleanup;
	}
	if ( nread == 0 ) {
	    break;
	}
	total += ( size_t )nread;
    }

    if ( total == 0 ) {
	fprintf( stderr, "%s: empty plist\n", __func__ );
	goto cleanup;
    }

    if (( cfdata = CFDataCreate( kCFAllocatorDefault,
		( const UInt8 * )buf, ( CFIndex )total )) == NULL ) {
	fprintf( stderr, "%s: failed to allocate plist data\n", __func__ );
	goto cleanup;
    }

    free( buf );
    buf = NULL;

    cfplist = CFPropertyListCreateWithData( kCFAllocatorDefault, cfdata,
		kCFPropertyListImmutable, &fmt, &cferr );
    if ( cfplist == NULL ) {
	fprintf( stderr, "%s: failed to parse plist: ", __func__ );
	duti_fprint_sanitized( stderr, plpath );
	fprintf( stderr, "\n" );
	goto cleanup;
    }

    if ( CFGetTypeID( cfplist ) != CFDictionaryGetTypeID()) {
	fprintf( stderr, "%s: plist root object must be a dictionary\n",
		__func__ );
	CFRelease( cfplist );
	cfplist = NULL;
	goto cleanup;
    }

    if ( !CFPropertyListIsValid( cfplist, fmt )) {
	duti_fprint_sanitized( stderr, plpath );
	fprintf( stderr, ": invalid plist\n" );
	CFRelease( cfplist );
	cfplist = NULL;
	goto cleanup;
    }

    *dr = ( CFDictionaryRef )cfplist;
    rc = 0;

cleanup:
    if ( buf != NULL ) {
	free( buf );
    }
    if ( cfdata != NULL ) {
	CFRelease( cfdata );
    }
    if ( cferr != NULL ) {
	CFRelease( cferr );
    }

    return( rc );
}

    int
read_plist( const char *plpath, CFDictionaryRef *dr )
{
    int			fd;
    int			rc;

    if ( plpath == NULL || dr == NULL ) {
	fprintf( stderr, "%s: invalid plist path\n", __func__ );
	return( -1 );
    }

    *dr = NULL;

    if (( fd = duti_open_regular_file( AT_FDCWD, plpath )) < 0 ) {
	fprintf( stderr, "%s: open ", __func__ );
	duti_fprint_sanitized( stderr, plpath );
	fprintf( stderr, ": %s\n", strerror( errno ));
	return( -1 );
    }

    rc = read_plist_fd( fd, plpath, dr );
    close( fd );

    return( rc );
}
