/*
 * Security regression unit tests for duti internal functions.
 *
 * Each test case runs in an isolated forked child process so that crashes
 * (SIGABRT from CoreFoundation type confusion, SIGSEGV from NULL deref, or
 * ASan/UBSan aborts from out-of-bounds memory access) are recorded as clean
 * failures without halting the remaining checks.
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "handler.h"
#include "plist.h"
#include "util.h"

/* Provide globals normally defined in duti.c when linking without duti.o */
int verbose = 0;
struct roles rtm[] = {
    { "none",   kLSRolesNone },
    { "viewer", kLSRolesViewer },
    { "editor", kLSRolesEditor },
    { "shell",  kLSRolesShell },
    { "all",    kLSRolesAll },
};

static int tests_run = 0;
static int tests_failed = 0;

typedef int ( *test_fn )( void );

    static void
run_isolated( const char *name, test_fn fn )
{
    pid_t	pid;
    int		status = 0;

    tests_run++;
    fflush( stdout );
    fflush( stderr );

    pid = fork();
    if ( pid < 0 ) {
	perror( "fork" );
	tests_failed++;
	return;
    }

    if ( pid == 0 ) {
	int rc = fn();
	_exit( rc == 0 ? 0 : 1 );
    }

    if ( waitpid( pid, &status, 0 ) < 0 ) {
	perror( "waitpid" );
	tests_failed++;
	return;
    }

    if ( WIFEXITED( status ) && WEXITSTATUS( status ) == 0 ) {
	return;
    }

    tests_failed++;
    if ( WIFSIGNALED( status )) {
	fprintf( stderr, "FAIL [security-unit]: %s (crashed with signal %d)\n",
		name, WTERMSIG( status ));
    } else if ( WIFEXITED( status )) {
	fprintf( stderr, "FAIL [security-unit]: %s (exited with status %d)\n",
		name, WEXITSTATUS( status ));
    } else {
	fprintf( stderr, "FAIL [security-unit]: %s (abnormal termination)\n",
		name );
    }
}

/* 1. parseline must not read/write past NUL on exact-sized heap buffer */
    static int
sec_parseline_single_token_oob( void )
{
    char	*buf = strdup( "onlyone" );
    char	**av = NULL;
    int		n;

    if ( buf == NULL ) {
	return( 1 );
    }
    n = parseline( buf, &av );
    free( buf );
    return( n == 1 ? 0 : 1 );
}

/* 2. parseline must not read/write past NUL on empty heap string */
    static int
sec_parseline_empty_oob( void )
{
    char	*buf = strdup( "" );
    char	**av = NULL;
    int		n;

    if ( buf == NULL ) {
	return( 1 );
    }
    n = parseline( buf, &av );
    free( buf );
    return( n == 0 ? 0 : 1 );
}

/* 3. parseline must strip leading whitespace from first token */
    static int
sec_parseline_leading_whitespace( void )
{
    char	buf[ 128 ];
    char	**av = NULL;
    int		n;

    strlcpy( buf, "   com.apple.Safari  public.html  all", sizeof( buf ));
    n = parseline( buf, &av );
    if ( n != 3 || av == NULL ) {
	return( 1 );
    }
    return(( strcmp( av[ 0 ], "com.apple.Safari" ) == 0 &&
	     strcmp( av[ 1 ], "public.html" ) == 0 &&
	     strcmp( av[ 2 ], "all" ) == 0 ) ? 0 : 1 );
}

/* 4. parseline must strip trailing whitespace and CR from last token */
    static int
sec_parseline_trailing_ws_crlf( void )
{
    char	buf[ 128 ];
    char	**av = NULL;
    int		n;

    strlcpy( buf, "com.apple.Safari public.html all   \r", sizeof( buf ));
    n = parseline( buf, &av );
    if ( n != 3 || av == NULL ) {
	return( 1 );
    }
    return( strcmp( av[ 2 ], "all" ) == 0 ? 0 : 1 );
}

/* 5. parseline must not merge extra 4th token into 3rd token */
    static int
sec_parseline_extra_tokens( void )
{
    char	buf[ 128 ];
    char	**av = NULL;
    int		n;

    strlcpy( buf, "com.apple.Safari public.html all extra_garbage",
	    sizeof( buf ));
    n = parseline( buf, &av );
    /* Must report > 3 tokens (or error), never silently accept as 3 tokens */
    return(( n != 3 ) ? 0 : 1 );
}

/* 6. parseline must safely handle NULL arguments */
    static int
sec_parseline_null( void )
{
    char	**av = NULL;
    char	buf[] = "a b";

    if ( parseline( NULL, &av ) >= 0 ) {
	return( 1 );
    }
    if ( parseline( buf, NULL ) >= 0 ) {
	return( 1 );
    }
    return( 0 );
}

/* 7. cf2c must reject non-CFStringRef (prevent CF type confusion crash) */
    static int
sec_cf2c_type_confusion( void )
{
    int		val = 42;
    CFNumberRef	num = CFNumberCreate( kCFAllocatorDefault,
	    kCFNumberIntType, &val );
    char	out[ 64 ];
    int		rc;

    if ( num == NULL ) {
	return( 1 );
    }
    rc = cf2c(( CFStringRef )num, out, ( int )sizeof( out ));
    CFRelease( num );
    return( rc == -1 ? 0 : 1 );
}

/* 8. cf2c must reject NULL output buffer and non-positive length */
    static int
sec_cf2c_bad_buffer( void )
{
    char	out[ 16 ];

    if ( cf2c( CFSTR( "test" ), NULL, 16 ) != -1 ) {
	return( 1 );
    }
    if ( cf2c( CFSTR( "test" ), out, 0 ) != -1 ) {
	return( 1 );
    }
    if ( cf2c( CFSTR( "test" ), out, -5 ) != -1 ) {
	return( 1 );
    }
    return( 0 );
}

/* 9. cfurl2path must reject non-CFURLRef (prevent CF type confusion crash) */
    static int
sec_cfurl2path_type_confusion( void )
{
    char	out[ 64 ];
    int		rc;

    rc = cfurl2path(( CFURLRef )CFSTR( "/Applications/Safari.app" ),
	    out, ( int )sizeof( out ));
    return( rc == -1 ? 0 : 1 );
}

/* 10. read_plist must reject plist whose root object is not a CFDictionary */
    static int
sec_read_plist_non_dict_root( void )
{
    char		tmpl[] = "/tmp/duti_sec_plist_XXXXXX";
    int			fd;
    FILE		*f;
    CFDictionaryRef	dict = NULL;
    int			rc;
    const char		*xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><array><string>not_a_dict</string></array></plist>\n";

    fd = mkstemp( tmpl );
    if ( fd < 0 ) {
	return( 1 );
    }
    f = fdopen( fd, "wb" );
    if ( f == NULL ) {
	close( fd );
	unlink( tmpl );
	return( 1 );
    }
    fwrite( xml, 1, strlen( xml ), f );
    fclose( f );

    rc = read_plist( tmpl, &dict );
    unlink( tmpl );

    if ( dict != NULL ) {
	CFRelease( dict );
	return( 1 );
    }
    return( rc == -1 ? 0 : 1 );
}

/* 11. duti_is_conformant_uti must handle NULL safely */
    static int
sec_conformant_uti_null( void )
{
    return( duti_is_conformant_uti( NULL ) == 0 ? 0 : 1 );
}

/* 12. duti_default_app_for_extension and duti_utis_for_extension handle NULL */
    static int
sec_extension_apis_null( void )
{
    if ( duti_default_app_for_extension( NULL ) == 0 ) {
	return( 1 );
    }
    if ( duti_utis_for_extension( NULL ) == 0 ) {
	return( 1 );
    }
    return( 0 );
}

/* 13. cf2c must reject CFStringRef containing embedded U+0000 NUL character */
    static int
sec_cf2c_embedded_nul( void )
{
    static const UInt8	raw[] = "com.apple.Safari\0evil";
    CFStringRef		s;
    char		out[ 64 ];
    int			rc;

    s = CFStringCreateWithBytes( kCFAllocatorDefault, raw,
	    ( CFIndex )( sizeof( raw ) - 1 ), kCFStringEncodingUTF8, false );
    if ( s == NULL ) {
	return( 1 );
    }
    rc = cf2c( s, out, ( int )sizeof( out ));
    CFRelease( s );
    return( rc == -1 ? 0 : 1 );
}

    int
main( void )
{
    nroles = ( int )( sizeof( rtm ) / sizeof( rtm[ 0 ] ));

    run_isolated( "parseline single-token heap OOB", sec_parseline_single_token_oob );
    run_isolated( "parseline empty-string heap OOB", sec_parseline_empty_oob );
    run_isolated( "parseline leading whitespace", sec_parseline_leading_whitespace );
    run_isolated( "parseline trailing whitespace & CRLF", sec_parseline_trailing_ws_crlf );
    run_isolated( "parseline rejects extra 4th token", sec_parseline_extra_tokens );
    run_isolated( "parseline NULL arguments", sec_parseline_null );
    run_isolated( "cf2c CF type confusion guard", sec_cf2c_type_confusion );
    run_isolated( "cf2c invalid buffer/length guard", sec_cf2c_bad_buffer );
    run_isolated( "cfurl2path CF type confusion guard", sec_cfurl2path_type_confusion );
    run_isolated( "read_plist non-dictionary root rejection", sec_read_plist_non_dict_root );
    run_isolated( "duti_is_conformant_uti NULL guard", sec_conformant_uti_null );
    run_isolated( "extension lookup NULL guards", sec_extension_apis_null );
    run_isolated( "cf2c embedded NUL rejection", sec_cf2c_embedded_nul );

    printf( "security unit tests: %d run, %d failed\n", tests_run, tests_failed );
    return( tests_failed == 0 ? 0 : 1 );
}
