#ifndef DUTI_HANDLER_H
#define DUTI_HANDLER_H

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>

struct roles {
    const char		*r_role;
    LSRolesMask		r_mask;
};

extern struct roles	rtm[];
extern int		nroles;
extern int		verbose;

#define DUTI_TYPE_URL_HANDLER		2
#define DUTI_TYPE_UTI_HANDLER		3

int		set_uti_handler( CFStringRef, CFStringRef, LSRolesMask );
int		set_url_handler( CFStringRef, CFStringRef );
int		fsethandler( char * );
int		fsethandler_fd( int, const char * );
int		psethandler( char * );
int		psethandler_fd( int, const char * );
int		duti_apply_regfile_fd( int, const char * );
int		dirsethandler( char * );
int		dirsethandler_fd( int, const char * );

int		uti_handler_show( char *uti, int showall );
int		duti_handler_set( char *, char *, char * );
int		duti_default_app_for_extension( char * );
int		duti_is_conformant_uti( CFStringRef );
int		duti_utis( char * );
int		duti_utis_for_extension( char * );

#endif /* DUTI_HANDLER_H */
