#ifndef DUTI_UTIL_H
#define DUTI_UTIL_H

#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdio.h>

#define DUTI_READLINE_OK	0
#define DUTI_READLINE_EOF	1
#define DUTI_READLINE_TOO_LONG	-1
#define DUTI_READLINE_NUL_BYTE	-2
#define DUTI_READLINE_ERROR	-3

int		parseline( char *, char *** );
int		duti_readline( FILE *, char *, size_t );
int		c2cf( const char *, CFStringRef * );
int		cf2c( CFStringRef, char *, int );
int		cfurl2path( CFURLRef, char *, int );

int		duti_is_valid_bundle_id( const char * );
int		duti_is_valid_url_scheme( const char * );
int		duti_is_valid_type_arg( const char * );
void		duti_fprint_sanitized( FILE *, const char * );
int		duti_open_regular_file( int, const char * );
int		duti_clear_nonblock( int );


struct ll {
    char	*l_path;
    struct ll	*l_next;
};

void		lladd( const char *, struct ll ** );

#endif /* DUTI_UTIL_H */
