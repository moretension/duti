#ifndef DUTI_TEST_LS_STUB_H
#define DUTI_TEST_LS_STUB_H

/*
 * Compile-time LaunchServices write stub for test builds.
 *
 * Included via -include before compiling duti sources for test executables so
 * that no test build can ever mutate the host macOS LaunchServices database,
 * even if executed outside a Seatbelt sandbox.
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

static inline OSStatus
duti_test_stub_set_role_handler(
	CFStringRef inContentType,
	LSRolesMask inRole,
	CFStringRef inHandlerBundleID )
{
    ( void )inContentType;
    ( void )inRole;
    ( void )inHandlerBundleID;
    return( -10822 ); /* kLSServerCommunicationErr */
}

static inline OSStatus
duti_test_stub_set_url_handler(
	CFStringRef inURLScheme,
	CFStringRef inHandlerBundleID )
{
    ( void )inURLScheme;
    ( void )inHandlerBundleID;
    return( -10822 ); /* kLSServerCommunicationErr */
}

#define LSSetDefaultRoleHandlerForContentType duti_test_stub_set_role_handler
#define LSSetDefaultHandlerForURLScheme duti_test_stub_set_url_handler

#endif /* DUTI_TEST_LS_STUB_H */
