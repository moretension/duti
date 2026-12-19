/*
 * Baseline unit tests for duti internal functions (util.c, plist.c, handler.c).
 *
 * These tests characterize existing legitimate behavior and must pass on both
 * the unmodified baseline code and after security hardening changes.
 * None of these tests mutate system LaunchServices default handlers.
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

#include <sys/stat.h>
#include <errno.h>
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

#define ASSERT_TRUE( cond, msg ) do { \
    tests_run++; \
    if ( !( cond )) { \
	fprintf( stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, ( msg )); \
	tests_failed++; \
    } \
} while ( 0 )

#define ASSERT_EQ_INT( got, want, msg ) do { \
    int _g = ( got ); \
    int _w = ( want ); \
    tests_run++; \
    if ( _g != _w ) { \
	fprintf( stderr, "FAIL [%s:%d]: %s (got %d, want %d)\n", \
		__FILE__, __LINE__, ( msg ), _g, _w ); \
	tests_failed++; \
    } \
} while ( 0 )

#define ASSERT_EQ_STR( got, want, msg ) do { \
    const char *_g = ( got ); \
    const char *_w = ( want ); \
    tests_run++; \
    if ( _g == NULL || strcmp( _g, _w ) != 0 ) { \
	fprintf( stderr, "FAIL [%s:%d]: %s (got \"%s\", want \"%s\")\n", \
		__FILE__, __LINE__, ( msg ), _g ? _g : "(null)", _w ); \
	tests_failed++; \
    } \
} while ( 0 )

    static int
write_temp_file( const char *dir, const char *name,
	const void *data, size_t len, char *outpath, size_t outsize )
{
    FILE	*f;
    int		n;

    n = snprintf( outpath, outsize, "%s/%s", dir, name );
    if ( n < 0 || ( size_t )n >= outsize ) {
	return( -1 );
    }
    if (( f = fopen( outpath, "wb" )) == NULL ) {
	return( -1 );
    }
    if ( len > 0 && fwrite( data, 1, len, f ) != len ) {
	fclose( f );
	return( -1 );
    }
    if ( fclose( f ) != 0 ) {
	return( -1 );
    }
    return( 0 );
}

    static void
test_parseline_valid( void )
{
    char	buf[ 256 ];
    char	**av = NULL;
    int		n;

    /* 3-token UTI line separated by spaces */
    memset( buf, 0, sizeof( buf ));
    strlcpy( buf, "com.apple.Safari public.html all", sizeof( buf ));
    n = parseline( buf, &av );
    ASSERT_EQ_INT( n, DUTI_TYPE_UTI_HANDLER, "parseline 3 tokens (spaces)" );
    ASSERT_EQ_STR( av[ 0 ], "com.apple.Safari", "parseline token 0" );
    ASSERT_EQ_STR( av[ 1 ], "public.html", "parseline token 1" );
    ASSERT_EQ_STR( av[ 2 ], "all", "parseline token 2" );

    /* 3-token UTI line separated by tabs and multiple spaces */
    memset( buf, 0, sizeof( buf ));
    strlcpy( buf, "org.videolan.vlc\t\tm4v   viewer", sizeof( buf ));
    n = parseline( buf, &av );
    ASSERT_EQ_INT( n, DUTI_TYPE_UTI_HANDLER, "parseline 3 tokens (tabs)" );
    ASSERT_EQ_STR( av[ 0 ], "org.videolan.vlc", "parseline tabs token 0" );
    ASSERT_EQ_STR( av[ 1 ], "m4v", "parseline tabs token 1" );
    ASSERT_EQ_STR( av[ 2 ], "viewer", "parseline tabs token 2" );

    /* 2-token URL scheme line */
    memset( buf, 0, sizeof( buf ));
    strlcpy( buf, "com.apple.Finder   ftp", sizeof( buf ));
    n = parseline( buf, &av );
    ASSERT_EQ_INT( n, DUTI_TYPE_URL_HANDLER, "parseline 2 tokens (URL)" );
    ASSERT_EQ_STR( av[ 0 ], "com.apple.Finder", "parseline URL token 0" );
    ASSERT_EQ_STR( av[ 1 ], "ftp", "parseline URL token 1" );

    /* 1-token invalid line in zero-padded buffer (like fgets buffer) */
    memset( buf, 0, sizeof( buf ));
    strlcpy( buf, "only_one_token", sizeof( buf ));
    n = parseline( buf, &av );
    ASSERT_EQ_INT( n, 1, "parseline 1 token returns 1" );
}

    static void
test_cf_string_conversions( void )
{
    CFStringRef	cf = NULL;
    char	out[ 128 ];
    char	small[ 4 ];

    /* ASCII round-trip */
    ASSERT_EQ_INT( c2cf( "com.apple.Safari", &cf ), 0, "c2cf ASCII" );
    ASSERT_TRUE( cf != NULL, "c2cf produced non-NULL CFStringRef" );
    ASSERT_EQ_INT( cf2c( cf, out, ( int )sizeof( out )), 0, "cf2c ASCII" );
    ASSERT_EQ_STR( out, "com.apple.Safari", "ASCII round-trip value" );
    ASSERT_EQ_INT( cf2c( cf, small, ( int )sizeof( small )), -1,
	    "cf2c rejects undersized buffer" );
    CFRelease( cf );
    cf = NULL;

    /* UTF-8 round-trip */
    ASSERT_EQ_INT( c2cf( "プレビュー-Äpfel", &cf ), 0, "c2cf UTF-8" );
    ASSERT_EQ_INT( cf2c( cf, out, ( int )sizeof( out )), 0, "cf2c UTF-8" );
    ASSERT_EQ_STR( out, "プレビュー-Äpfel", "UTF-8 round-trip value" );
    CFRelease( cf );
    cf = NULL;

    /* Empty string round-trip */
    ASSERT_EQ_INT( c2cf( "", &cf ), 0, "c2cf empty string" );
    ASSERT_EQ_INT( cf2c( cf, out, ( int )sizeof( out )), 0, "cf2c empty string" );
    ASSERT_EQ_STR( out, "", "empty string round-trip value" );
    CFRelease( cf );
    cf = NULL;

    /* NULL arguments */
    ASSERT_EQ_INT( c2cf( NULL, &cf ), -1, "c2cf rejects NULL C string" );
    ASSERT_EQ_INT( cf2c( NULL, out, ( int )sizeof( out )), -1,
	    "cf2c rejects NULL CFStringRef" );
}

    static void
test_cfurl2path( void )
{
    const char	*sample = "/Applications/Safari.app";
    CFURLRef	url;
    char	out[ 256 ];
    char	small[ 4 ];

    url = CFURLCreateFromFileSystemRepresentation( kCFAllocatorDefault,
	    ( const UInt8 * )sample, ( CFIndex )strlen( sample ), true );
    ASSERT_TRUE( url != NULL, "CFURLCreateFromFileSystemRepresentation" );

    ASSERT_EQ_INT( cfurl2path( url, out, ( int )sizeof( out )), 0,
	    "cfurl2path valid URL" );
    ASSERT_EQ_STR( out, sample, "cfurl2path round-trip path" );

    ASSERT_EQ_INT( cfurl2path( url, small, ( int )sizeof( small )), -1,
	    "cfurl2path rejects undersized buffer" );
    CFRelease( url );

    ASSERT_EQ_INT( cfurl2path( NULL, out, ( int )sizeof( out )), -1,
	    "cfurl2path rejects NULL CFURLRef" );
}

    static int
call_handler_set_capture_stderr( char *bid, char *type, char *role,
	char *errbuf, size_t errsize )
{
    int		pfd[ 2 ];
    int		saved_stderr;
    int		rc;
    size_t	total = 0;
    ssize_t	nread;

    errbuf[ 0 ] = '\0';
    if ( pipe( pfd ) != 0 ) {
	return( -1 );
    }

    fflush( stderr );
    saved_stderr = dup( STDERR_FILENO );
    if ( saved_stderr < 0 ) {
	close( pfd[ 0 ] );
	close( pfd[ 1 ] );
	return( -1 );
    }

    if ( dup2( pfd[ 1 ], STDERR_FILENO ) < 0 ) {
	close( saved_stderr );
	close( pfd[ 0 ] );
	close( pfd[ 1 ] );
	return( -1 );
    }
    close( pfd[ 1 ] );

    rc = duti_handler_set( bid, type, role );

    fflush( stderr );
    ( void )dup2( saved_stderr, STDERR_FILENO );
    close( saved_stderr );

    while ( total + 1 < errsize &&
	    ( nread = read( pfd[ 0 ], errbuf + total,
		    errsize - 1 - total )) > 0 ) {
	total += ( size_t )nread;
    }
    errbuf[ total ] = '\0';
    close( pfd[ 0 ] );

    return( rc );
}

    static void
test_read_plist_and_psethandler( const char *tmpdir )
{
    char		path[ 512 ];
    CFDictionaryRef	dict = NULL;
    CFArrayRef		arr;
    CFDataRef		bin_data = NULL;

    const char *valid_empty_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
	"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
	"<plist version=\"1.0\">\n"
	"<dict>\n"
	"  <key>DUTISettings</key>\n"
	"  <array/>\n"
	"</dict>\n"
	"</plist>\n";

    const char *missing_settings_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><dict><key>Other</key><string>x</string></dict></plist>\n";

    const char *missing_bid_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><dict><key>DUTISettings</key><array>"
	"<dict><key>DUTIURLScheme</key><string>ftp</string></dict>"
	"</array></dict></plist>\n";

    const char *missing_role_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><dict><key>DUTISettings</key><array>"
	"<dict><key>DUTIBundleIdentifier</key><string>com.apple.Safari</string>"
	"<key>DUTIUniformTypeIdentifier</key><string>public.html</string></dict>"
	"</array></dict></plist>\n";

    const char *invalid_entry_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><dict><key>DUTISettings</key><array>"
	"<dict><key>DUTIBundleIdentifier</key><string>com.apple.Safari</string></dict>"
	"</array></dict></plist>\n";

    const char *bad_role_xml =
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	"<plist version=\"1.0\"><dict><key>DUTISettings</key><array>"
	"<dict><key>DUTIBundleIdentifier</key><string>com.apple.Safari</string>"
	"<key>DUTIUniformTypeIdentifier</key><string>public.html</string>"
	"<key>DUTIRole</key><string>bogusrole</string></dict>"
	"</array></dict></plist>\n";

    const char *malformed_xml = "<plist><dict><unclosed>";

    /* Valid XML plist */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "valid_empty.plist",
	    valid_empty_xml, strlen( valid_empty_xml ), path, sizeof( path )),
	    0, "write valid_empty.plist" );
    ASSERT_EQ_INT( read_plist( path, &dict ), 0, "read_plist valid XML" );
    ASSERT_TRUE( dict != NULL, "read_plist returned non-NULL dict" );
    if ( dict != NULL ) {
	arr = CFDictionaryGetValue( dict, DUTI_KEY_SETTINGS );
	ASSERT_TRUE( arr != NULL, "DUTISettings key present" );
	ASSERT_EQ_INT(( int )CFArrayGetCount( arr ), 0, "DUTISettings empty" );

	/* Also verify binary plist reading */
	bin_data = CFPropertyListCreateData( kCFAllocatorDefault, dict,
		kCFPropertyListBinaryFormat_v1_0, 0, NULL );
	ASSERT_TRUE( bin_data != NULL, "create binary plist data" );
	CFRelease( dict );
	dict = NULL;
    }
    ASSERT_EQ_INT( psethandler( path ), 0, "psethandler empty settings succeeds" );

    if ( bin_data != NULL ) {
	ASSERT_EQ_INT( write_temp_file( tmpdir, "valid_bin.plist",
		CFDataGetBytePtr( bin_data ),
		( size_t )CFDataGetLength( bin_data ), path, sizeof( path )),
		0, "write valid_bin.plist" );
	CFRelease( bin_data );
	ASSERT_EQ_INT( read_plist( path, &dict ), 0, "read_plist valid binary" );
	ASSERT_TRUE( dict != NULL, "binary plist returned non-NULL dict" );
	if ( dict != NULL ) {
	    CFRelease( dict );
	    dict = NULL;
	}
	ASSERT_EQ_INT( psethandler( path ), 0, "psethandler binary plist succeeds" );
    }

    /* Missing DUTISettings */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "no_settings.plist",
	    missing_settings_xml, strlen( missing_settings_xml ),
	    path, sizeof( path )), 0, "write no_settings.plist" );
    ASSERT_EQ_INT( psethandler( path ), 1, "psethandler missing DUTISettings" );

    /* Missing bundle ID */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "no_bid.plist", missing_bid_xml,
	    strlen( missing_bid_xml ), path, sizeof( path )),
	    0, "write no_bid.plist" );
    ASSERT_EQ_INT( psethandler( path ), 1, "psethandler missing bundle ID" );

    /* Missing role */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "no_role.plist", missing_role_xml,
	    strlen( missing_role_xml ), path, sizeof( path )),
	    0, "write no_role.plist" );
    ASSERT_EQ_INT( psethandler( path ), 1, "psethandler missing role" );

    /* Entry with neither UTI nor URL scheme */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "invalid_entry.plist",
	    invalid_entry_xml, strlen( invalid_entry_xml ),
	    path, sizeof( path )), 0, "write invalid_entry.plist" );
    ASSERT_EQ_INT( psethandler( path ), 1, "psethandler invalid entry" );

    /* Valid structure with unrecognized role */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "bad_role.plist", bad_role_xml,
	    strlen( bad_role_xml ), path, sizeof( path )),
	    0, "write bad_role.plist" );
    ASSERT_EQ_INT( psethandler( path ), 1, "psethandler bad role returns 1" );

    /* Malformed XML */
    ASSERT_EQ_INT( write_temp_file( tmpdir, "malformed.plist", malformed_xml,
	    strlen( malformed_xml ), path, sizeof( path )),
	    0, "write malformed.plist" );
    ASSERT_EQ_INT( read_plist( path, &dict ), -1, "read_plist malformed XML" );
    ASSERT_TRUE( dict == NULL, "read_plist sets NULL on malformed XML" );

    /* Missing / NULL path */
    ASSERT_EQ_INT( read_plist( NULL, &dict ), -1, "read_plist NULL path" );
    ASSERT_EQ_INT( read_plist( "/nonexistent/duti/test.plist", &dict ), -1,
	    "read_plist nonexistent path" );
    ASSERT_EQ_INT( psethandler( NULL ), 1, "psethandler NULL path" );
}

    static void
test_handler_validation( void )
{
    static char * const valid_roles[] = {
	"ALL", "Viewer", "Editor", "Shell", "None",
	"all", "viewer", "editor", "shell", "none"
    };
    char		errbuf[ 512 ];
    size_t		i;
    int			rc;

    /* Invalid role must fail specifically at role lookup */
    rc = call_handler_set_capture_stderr( "com.apple.Safari", "public.html",
	    "bogus", errbuf, sizeof( errbuf ));
    ASSERT_EQ_INT( rc, 2, "duti_handler_set rejects bogus role" );
    ASSERT_TRUE( strstr( errbuf, "unrecognized" ) != NULL,
	    "bogus role emits unrecognized diagnostic" );

    /* Valid roles (case-insensitive) must pass role lookup and hit empty-type check */
    for ( i = 0; i < sizeof( valid_roles ) / sizeof( valid_roles[ 0 ] ); i++ ) {
	rc = call_handler_set_capture_stderr( "com.apple.Safari", ".",
		valid_roles[ i ], errbuf, sizeof( errbuf ));
	ASSERT_EQ_INT( rc, 2, "duti_handler_set accepts role and rejects '.'" );
	ASSERT_TRUE( strstr( errbuf, "invalid empty type" ) != NULL,
		"recognized role reaches empty-type diagnostic" );
	ASSERT_TRUE( strstr( errbuf, "unrecognized" ) == NULL,
		"recognized role does not emit unrecognized diagnostic" );
    }

    /* Unregistered extension resolves to dyn.* and fails before LaunchServices write */
    ASSERT_EQ_INT( duti_handler_set( "com.apple.Safari",
	    ".dutitestnonexistentext987654", "all" ),
	    2, "duti_handler_set rejects dynamic UTI from unknown extension" );

    /* Unregistered MIME type resolves to dyn.* and fails before LaunchServices write */
    ASSERT_EQ_INT( duti_handler_set( "com.apple.Safari",
	    "application/x-duti-test-nonexistent-987654", "all" ),
	    2, "duti_handler_set rejects dynamic UTI from unknown MIME type" );

    /* Non-conformant UTI fails before LaunchServices write */
    ASSERT_EQ_INT( duti_handler_set( "com.apple.Safari",
	    "com.example.duti.nonconformant.test987654", "all" ),
	    2, "duti_handler_set rejects non-conformant UTI" );

    /* NULL / empty extension checks */
    ASSERT_EQ_INT( uti_handler_show( NULL, 0 ), 2, "uti_handler_show NULL" );
    ASSERT_EQ_INT( duti_utis( NULL ), 2, "duti_utis NULL" );
    ASSERT_EQ_INT( duti_default_app_for_extension( "." ), 2,
	    "duti_default_app_for_extension dot" );
    ASSERT_EQ_INT( duti_default_app_for_extension( "foo." ), 2,
	    "duti_default_app_for_extension trailing dot" );
    ASSERT_EQ_INT( duti_utis_for_extension( "." ), 2,
	    "duti_utis_for_extension dot" );
    ASSERT_EQ_INT( duti_utis_for_extension( "foo." ), 2,
	    "duti_utis_for_extension trailing dot" );
}

    int
main( void )
{
    char	tmpl[] = "/tmp/duti_unit_XXXXXX";
    char	*tmpdir;

    nroles = ( int )( sizeof( rtm ) / sizeof( rtm[ 0 ] ));

    tmpdir = mkdtemp( tmpl );
    if ( tmpdir == NULL ) {
	perror( "mkdtemp" );
	return( 1 );
    }

    test_parseline_valid();
    test_cf_string_conversions();
    test_cfurl2path();
    test_read_plist_and_psethandler( tmpdir );
    test_handler_validation();

    /* Clean up temp files without invoking a shell */
    {
	static const char * const files[] = {
	    "valid_empty.plist", "valid_bin.plist", "no_settings.plist",
	    "no_bid.plist", "no_role.plist", "invalid_entry.plist",
	    "bad_role.plist", "malformed.plist"
	};
	size_t i;
	char fpath[ 512 ];
	for ( i = 0; i < sizeof( files ) / sizeof( files[ 0 ] ); i++ ) {
	    if ( snprintf( fpath, sizeof( fpath ), "%s/%s",
		    tmpdir, files[ i ] ) < ( int )sizeof( fpath )) {
		( void )unlink( fpath );
	    }
	}
	( void )rmdir( tmpdir );
    }

    printf( "unit tests: %d run, %d failed\n", tests_run, tests_failed );
    return( tests_failed == 0 ? 0 : 1 );
}
