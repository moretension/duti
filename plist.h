#ifndef DUTI_PLIST_H
#define DUTI_PLIST_H

#include <CoreFoundation/CoreFoundation.h>

#define DUTI_MAX_PLIST_SIZE	( 16 * 1024 * 1024 )

int		read_plist( const char *, CFDictionaryRef * );
int		read_plist_fd( int, const char *, CFDictionaryRef * );

/* plist keys */
#define DUTI_KEY_SETTINGS	CFSTR( "DUTISettings" )
#define DUTI_KEY_BUNDLEID	CFSTR( "DUTIBundleIdentifier" )
#define DUTI_KEY_UTI		CFSTR( "DUTIUniformTypeIdentifier" )
#define DUTI_KEY_ROLE		CFSTR( "DUTIRole" )
#define DUTI_KEY_URLSCHEME	CFSTR( "DUTIURLScheme" )

#endif /* DUTI_PLIST_H */
