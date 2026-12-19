AC_DEFUN([DUTI_CHECK_SDK],
[
    AC_MSG_CHECKING(which SDK to use)
    AC_ARG_WITH(macosx-sdk,
	    AS_HELP_STRING([--with-macosx-sdk=DIR], [path to SDK]),
	    macosx_sdk="$withval")

    sdk_path="/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs"
    macosx_arches=""

    case "${host_os}" in
	darwin8*|darwin9*|darwin10*|darwin11*|darwin12*|darwin13*)
	    AC_MSG_ERROR([${host_os} is not supported; macOS 10.10 (darwin14) or later is required])
	    ;;

	darwin14*)
	    sdk_path="${sdk_path}/MacOSX10.10.sdk"
	    ;;

	darwin15*|darwin16*|darwin17*|darwin18*)
	    sdk_path="${sdk_path}/MacOSX.sdk"
	    ;;

	darwin19*)
	    sdk_path="${sdk_path}/MacOSX.sdk"
	    macosx_arches="-arch x86_64"
	    ;;

	darwin20*|darwin21*|darwin22*|darwin23*|darwin24*|darwin25*|darwin*)
	    sdk_path="${sdk_path}/MacOSX.sdk"
	    macosx_arches="-arch x86_64 -arch arm64"
	    ;;

	*)
	    AC_MSG_ERROR([${host_os} is not a supported system])
    esac

    if test -z "$macosx_sdk"; then
	if test ! -d "$sdk_path"; then
	    xcrun_sdk=`xcrun --show-sdk-path 2>/dev/null`
	    if test -n "$xcrun_sdk" && test -d "$xcrun_sdk"; then
		sdk_path="$xcrun_sdk"
	    fi
	fi
	macosx_sdk="$sdk_path"
    fi

    AC_SUBST(macosx_arches)
    AC_SUBST(macosx_sdk)
    AC_MSG_RESULT([$macosx_sdk])
])

AC_DEFUN([DUTI_CHECK_DEPLOYMENT_TARGET],
[
    AC_MSG_CHECKING(Mac OS X deployment target)

    AC_ARG_WITH(macosx-deployment-target,
	    AS_HELP_STRING([--with-macosx-deployment-target=VERSION],
	    [OS version (minimum 10.10)]), macosx_dep_target="$withval")

    case "${host_os}" in
	darwin8*|darwin9*|darwin10*|darwin11*|darwin12*|darwin13*)
	    AC_MSG_ERROR([${host_os} is not supported; macOS 10.10 (darwin14) or later is required])
	    ;;

	darwin14*)
	    dep_target="10.10"
	    ;;

	darwin15*)
	    dep_target="10.11"
	    ;;

	darwin16*)
	    dep_target="10.12"
	    ;;

	darwin17*)
	    dep_target="10.13"
	    ;;

	darwin18*)
	    dep_target="10.14"
	    ;;

	darwin19*)
	    dep_target="10.15"
	    ;;

	darwin20*)
	    dep_target="11"
	    ;;

	darwin21*)
	    dep_target="12"
	    ;;

	darwin22*)
	    dep_target="13"
	    ;;

	darwin23*)
	    dep_target="14"
	    ;;

	darwin24*)
	    dep_target="15"
	    ;;

	darwin25*)
	    dep_target="26"
	    ;;

	darwin*)
	    dep_target=`sw_vers -productVersion 2>/dev/null | cut -d. -f1`
	    if test -z "$dep_target"; then
		dep_target="11"
	    fi
	    ;;
    esac

    if test -z "$macosx_dep_target"; then
	macosx_dep_target="$dep_target"
    fi

    if ! printf '%s\n' "$macosx_dep_target" | ${AWK:-awk} -F. '
	{
	    if (NF < 1 || NF > 3) exit 1
	    for (i = 1; i <= NF; i++) {
		if (length($i) == 0) exit 1
		for (j = 1; j <= length($i); j++) {
		    c = substr($i, j, 1)
		    if (c < "0" || c > "9") exit 1
		}
	    }
	    i = 1; maj = $i + 0
	    i = 2; min = (NF >= 2) ? ($i + 0) : 0
	    if (maj > 10 || (maj == 10 && min >= 10)) exit 0
	    exit 1
	}
    '; then
	AC_MSG_ERROR([macOS deployment target $macosx_dep_target is unsupported; minimum is 10.10])
    fi

    AC_SUBST(macosx_dep_target)
    AC_MSG_RESULT([$macosx_dep_target])
])

AC_DEFUN([DUTI_CHECK_CFLAG],
[
    AC_MSG_CHECKING([whether $CC accepts $1])
    duti_saved_cflags="$CFLAGS"
    CFLAGS="$CFLAGS $1"
    AC_COMPILE_IFELSE(
	[AC_LANG_PROGRAM([], [])],
	[AC_MSG_RESULT([yes])
	 OPTOPTS="$OPTOPTS $1"],
	[AC_MSG_RESULT([no])])
    CFLAGS="$duti_saved_cflags"
])
