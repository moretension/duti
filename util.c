#include <CoreFoundation/CoreFoundation.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

/*
 * parseline: a simple argument parser.
 *
 * parameters:
 *	line: buffer containing NUL-terminated string to parse. Modified.
 *	lineav: argv resulting from parsing (valid until next call).
 *
 * return value:
 *	>= 0: number of tokens parsed (up to 4; > 3 indicates extra tokens)
 *	-1: invalid argument
 */
    int
parseline( char *line, char ***lineav )
{
    static char		*pav[ 5 ];
    char		*p;
    int			i;

    if ( line == NULL || lineav == NULL ) {
	return( -1 );
    }

    for ( i = 0; i < 5; i++ ) {
	pav[ i ] = NULL;
    }

    p = line;
    i = 0;
    while ( i < 4 ) {
	while ( *p != '\0' && isspace(( unsigned char )*p )) {
	    p++;
	}
	if ( *p == '\0' ) {
	    break;
	}

	pav[ i++ ] = p;

	while ( *p != '\0' && !isspace(( unsigned char )*p )) {
	    p++;
	}
	if ( *p != '\0' ) {
	    *p++ = '\0';
	}
    }

    *lineav = pav;

    return( i );
}

/*
 * duti_readline: read one bounded line from a FILE stream.
 *
 * Rejects embedded NUL bytes and lines longer than size - 1 bytes
 * without allocating unbounded memory. Strips optional trailing CR (CRLF).
 */
    int
duti_readline( FILE *f, char *buf, size_t size )
{
    size_t		len = 0;
    int			c;
    int			saw_crlf = 0;

    if ( f == NULL || buf == NULL || size < 2 ) {
	return( DUTI_READLINE_ERROR );
    }

    while (( c = getc( f )) != EOF ) {
	if ( c == '\n' ) {
	    break;
	}
	if ( c == '\0' ) {
	    buf[ 0 ] = '\0';
	    return( DUTI_READLINE_NUL_BYTE );
	}
	if ( len >= size - 1 ) {
	    if ( c == '\r' ) {
		int next = getc( f );
		if ( next == '\n' ) {
		    saw_crlf = 1;
		    break;
		}
		if ( next == '\0' ) {
		    buf[ 0 ] = '\0';
		    return( DUTI_READLINE_NUL_BYTE );
		}
		if ( next == EOF && ferror( f )) {
		    buf[ 0 ] = '\0';
		    return( DUTI_READLINE_ERROR );
		}
	    }
	    buf[ 0 ] = '\0';
	    return( DUTI_READLINE_TOO_LONG );
	}
	buf[ len++ ] = ( char )c;
    }

    if ( c == EOF ) {
	if ( ferror( f )) {
	    buf[ 0 ] = '\0';
	    return( DUTI_READLINE_ERROR );
	}
	if ( len == 0 ) {
	    buf[ 0 ] = '\0';
	    return( DUTI_READLINE_EOF );
	}
    }

    if ( !saw_crlf && len > 0 && buf[ len - 1 ] == '\r' ) {
	len--;
    }
    buf[ len ] = '\0';

    return( DUTI_READLINE_OK );
}

/*
 * c2cf: convert a C string to CFStringRef
 *
 * parameters:
 *	cstr: the C string to convert
 *	cfstr: will point to result of conversion. must be CFRelease'd.
 *
 * return value:
 *	 0: success
 *	-1: failure
 */
    int
c2cf( const char *cstr, CFStringRef *cfstr )
{
    CFStringRef		cftmp;
    size_t		slen;

    if ( cstr == NULL || cfstr == NULL ) {
	fprintf( stderr, "%s: null argument\n", __func__ );
	return( -1 );
    }

    slen = strlen( cstr );
    if ( slen > ( size_t )INT_MAX ) {
	fprintf( stderr, "%s: string too long\n", __func__ );
	return( -1 );
    }

    if (( cftmp = CFStringCreateWithBytes( kCFAllocatorDefault,
			( const UInt8 * )cstr, ( CFIndex )slen,
			kCFStringEncodingUTF8, false )) == NULL ) {
	fprintf( stderr, "Failed to convert C string to CFStringRef\n" );
	return( -1 );
    }

    *cfstr = cftmp;

    return( 0 );
}

/*
 * cf2c: convert a CFStringRef to a C string
 *
 * parameters:
 *	cfstr: CFStringRef to convert to C string
 *	cstr: char buffer that will contain result of conversion
 *	len: size of cstr buffer
 *
 * return value:
 *	-1: conversion failed
 *	 0: success
 */
    int
cf2c( CFStringRef cfstr, char *cstr, int len )
{
    CFIndex		cf_len;
    CFIndex		used = 0;
    CFIndex		converted;

    if ( cfstr == NULL || cstr == NULL || len <= 0 ) {
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( -1 );
    }

    if ( CFGetTypeID( cfstr ) != CFStringGetTypeID()) {
	fprintf( stderr, "%s: object is not a CFStringRef\n", __func__ );
	return( -1 );
    }

    cf_len = CFStringGetLength( cfstr );
    if ( cf_len == 0 ) {
	cstr[ 0 ] = '\0';
	return( 0 );
    }

    converted = CFStringGetBytes( cfstr, CFRangeMake( 0, cf_len ),
		kCFStringEncodingUTF8, 0, false,
		( UInt8 * )cstr, ( CFIndex )( len - 1 ), &used );
    if ( converted != cf_len || used < 0 || used >= ( CFIndex )len ) {
	fprintf( stderr, "Failed to convert CFStringRef to C String\n" );
	return( -1 );
    }

    if ( used > 0 && memchr( cstr, '\0', ( size_t )used ) != NULL ) {
	cstr[ 0 ] = '\0';
	fprintf( stderr, "%s: embedded NUL character not allowed\n", __func__ );
	return( -1 );
    }

    cstr[ used ] = '\0';

    return( 0 );
}

/*
 * cfurl2path: convert a CFURLRef to a POSIX C string path
 *
 * parameters:
 *	cfurl: CFURLRef to convert to C string path
 *	cstr: char buffer that will contain result of conversion
 *	len: size of cstr buffer
 *
 * return value:
 *	-1: conversion failed
 *	 0: success
 */
    int
cfurl2path( CFURLRef cfurl, char *cstr, int len )
{
    if ( cfurl == NULL || cstr == NULL || len <= 0 ) {
	fprintf( stderr, "%s: invalid argument\n", __func__ );
	return( -1 );
    }

    if ( CFGetTypeID( cfurl ) != CFURLGetTypeID()) {
	fprintf( stderr, "%s: object is not a CFURLRef\n", __func__ );
	return( -1 );
    }

    if ( !CFURLGetFileSystemRepresentation( cfurl, true,
		( UInt8 * )cstr, ( CFIndex )len )) {
	fprintf( stderr, "Failed to convert CFURLRef to C path\n" );
	return( -1 );
    }

    return( 0 );
}

/*
 * Check whether string contains C0 control chars, DEL, whitespace,
 * or UTF-8 C1 control chars (U+0080..U+009F: 0xC2 0x80..0x9F).
 * When forbid_bundle_delims is non-zero, also rejects '/' and ':' (while
 * preserving '/' for MIME types when zero).
 */
    static int
has_unsafe_chars( const char *s, int forbid_bundle_delims )
{
    const unsigned char	*p = ( const unsigned char * )s;

    while ( *p != '\0' ) {
	if ( *p < 0x20 || *p == 0x7F || isspace( *p ) || *p == '\\' ) {
	    return( 1 );
	}
	if ( forbid_bundle_delims && ( *p == '/' || *p == ':' )) {
	    return( 1 );
	}
	if ( *p == 0xC2 && p[ 1 ] >= 0x80 && p[ 1 ] <= 0x9F ) {
	    return( 1 );
	}
	p++;
    }

    return( 0 );
}

    int
duti_is_valid_bundle_id( const char *bid )
{
    size_t		len;

    if ( bid == NULL || *bid == '\0' ) {
	return( 0 );
    }

    len = strlen( bid );
    if ( len >= MAXPATHLEN ) {
	return( 0 );
    }

    return( !has_unsafe_chars( bid, 1 ));
}

    int
duti_is_valid_url_scheme( const char *scheme )
{
    const unsigned char	*p;
    size_t		len;

    if ( scheme == NULL || *scheme == '\0' ) {
	return( 0 );
    }

    len = strlen( scheme );
    if ( len > 255 ) {
	return( 0 );
    }

    p = ( const unsigned char * )scheme;
    if ( !isalnum( *p )) {
	return( 0 );
    }

    for ( p++; *p != '\0'; p++ ) {
	if ( !( isalnum( *p ) || *p == '+' || *p == '-' ||
		*p == '.' || *p == '_' )) {
	    return( 0 );
	}
    }

    return( 1 );
}

    int
duti_is_valid_type_arg( const char *type )
{
    size_t		len;

    if ( type == NULL || *type == '\0' ) {
	return( 0 );
    }

    len = strlen( type );
    if ( len >= MAXPATHLEN ) {
	return( 0 );
    }

    return( !has_unsafe_chars( type, 0 ));
}

/*
 * duti_fprint_sanitized: write a string to stream while escaping C0/C1/DEL
 * control characters to prevent terminal escape injection and line forging.
 * Preserves printable ASCII and valid non-control UTF-8 sequences.
 */
    void
duti_fprint_sanitized( FILE *stream, const char *s )
{
    const unsigned char	*p;

    if ( stream == NULL || s == NULL ) {
	return;
    }

    for ( p = ( const unsigned char * )s; *p != '\0'; p++ ) {
	if ( *p < 0x20 || *p == 0x7F ) {
	    fprintf( stream, "\\x%02x", ( unsigned int )*p );
	} else if ( *p == 0xC2 && p[ 1 ] >= 0x80 && p[ 1 ] <= 0x9F ) {
	    fprintf( stream, "\\x%02x\\x%02x",
		    ( unsigned int )*p, ( unsigned int )p[ 1 ] );
	    p++;
	} else {
	    fputc(( int )*p, stream );
	}
    }
}

    int
duti_clear_nonblock( int fd )
{
    int			flags;

    if (( flags = fcntl( fd, F_GETFL )) == -1 ) {
	return( -1 );
    }
    if (( flags & O_NONBLOCK ) != 0 ) {
	if ( fcntl( fd, F_SETFL, flags & ~O_NONBLOCK ) == -1 ) {
	    return( -1 );
	}
    }

    return( 0 );
}

/*
 * duti_open_regular_file: open a file without TOCTOU or FIFO-blocking hazards.
 *
 * Uses O_NONBLOCK | O_CLOEXEC, validates S_ISREG via fstat on the opened
 * descriptor, and clears O_NONBLOCK before returning the descriptor.
 */
    int
duti_open_regular_file( int dirfd, const char *path )
{
    struct stat		st;
    int			fd;

    if ( path == NULL ) {
	errno = EINVAL;
	return( -1 );
    }

    fd = openat( dirfd, path, O_RDONLY | O_NONBLOCK | O_CLOEXEC );
    if ( fd < 0 ) {
	return( -1 );
    }

    if ( fstat( fd, &st ) != 0 ) {
	int saved_errno = errno;
	close( fd );
	errno = saved_errno;
	return( -1 );
    }

    if ( !S_ISREG( st.st_mode )) {
	close( fd );
	errno = EINVAL;
	return( -1 );
    }

    if ( duti_clear_nonblock( fd ) != 0 ) {
	int saved_errno = errno;
	close( fd );
	errno = saved_errno;
	return( -1 );
    }

    return( fd );
}

    void
lladd( const char *path, struct ll **head )
{
    struct ll		*new;
    struct ll		**cur;

    if ( path == NULL || head == NULL ) {
	return;
    }
    if (( new = ( struct ll * )malloc( sizeof( struct ll ))) == NULL ) {
	perror( "malloc" );
	exit( 2 );
    }
    if (( new->l_path = strdup( path )) == NULL ) {
	free( new );
	perror( "strdup" );
	exit( 2 );
    }
    for ( cur = head; *cur != NULL; cur = &( *cur )->l_next ) {
	if ( strcmp(( *cur )->l_path, new->l_path ) > 0 ) {
	    break;
	}
    }
    new->l_next = *cur;
    *cur = new;
}
