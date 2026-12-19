
# Process with autoconf to create configure script

AC_INIT([dh], [INTERNAL], [nosupport@all])
AC_PREREQ([2.52])
AC_COPYRIGHT([Copyright released into the public domain by Andrew Mortensen, January 2008.])
AC_CONFIG_SRCDIR([duti.c])

build_date=`date "+%B %d, %Y"`
AC_SUBST(build_date)

# program checks
AC_PROG_AWK
AC_PROG_CC
AC_PROG_INSTALL

AC_CANONICAL_HOST
DUTI_CHECK_SDK
DUTI_CHECK_DEPLOYMENT_TARGET

# function checks
AC_CHECK_FUNC(strlcpy,have_strlcpy=yes,)
if test "x_$have_strlcpy" = "x_"; then
    AC_MSG_ERROR([required function strlcpy not found.])
fi

if test "x_$OPTOPTS" = "x_"; then
    if test "x_$GCC" = "x_yes"; then
	DUTI_CHECK_CFLAG([-fstack-protector-strong])
	DUTI_CHECK_CFLAG([-D_FORTIFY_SOURCE=2])
	DUTI_CHECK_CFLAG([-fno-common])
	DUTI_CHECK_CFLAG([-Wall])
	DUTI_CHECK_CFLAG([-Wextra])
	DUTI_CHECK_CFLAG([-Wmissing-prototypes])
	DUTI_CHECK_CFLAG([-Wstrict-prototypes])
	DUTI_CHECK_CFLAG([-Wformat=2])
	DUTI_CHECK_CFLAG([-Wformat-security])
	DUTI_CHECK_CFLAG([-Werror=format-security])
	DUTI_CHECK_CFLAG([-Werror=implicit-function-declaration])
	DUTI_CHECK_CFLAG([-Werror=return-type])
    fi
fi
AC_SUBST(OPTOPTS)

AC_CONFIG_FILES([Makefile version.c])
AC_OUTPUT
