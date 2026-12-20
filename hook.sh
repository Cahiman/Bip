#!/bin/sh
#
# hook.sh — Hooks a git repository up to Bip.
#
# Usage: ./hook.sh ~/path/to/repo   (or: make hook REPO=~/path/to/repo)
#
# Appends LINE (below) to the repo's post-commit hook: on every commit, the
# time is appended to ~/.bip/commits, which Bip reads every second.
#   - an existing post-commit is extended at the end, never overwritten;
#   - the line is never added twice;
#   - the hook is made executable.
# Nothing is written outside the repo: no git config, no shared hooks.

LINE='mkdir -p "$HOME/.bip" && date +%s >> "$HOME/.bip/commits"'
COMMENT='# Bip: every commit makes Bip happy (added by hook.sh)'

fail()
{
	echo "hook.sh: $1" >&2
	exit 1
}

# With zsh, "make hook REPO=~/x" passes the "~" as is
expand_tilde()
{
	case $1 in
		"~")	printf '%s\n' "$HOME" ;;
		"~/"*)	printf '%s\n' "$HOME/${1#\~/}" ;;
		*)		printf '%s\n' "$1" ;;
	esac
}

# Absolute path, without ".." or links, of a folder that exists. /bin/pwd
# gives the name as stored on disk, like git does: the shell's built-in pwd
# keeps the case it was typed with ("dev" for a "Dev" folder on macOS)
absolute()
{
	[ -n "$1" ] && (cd "$1" 2>/dev/null && /bin/pwd -P)
}

# ========================================================================== #
#  Finding the hooks folder                                                  #
# ========================================================================== #

# Prints the hooks folder of repo $1 (created if missing)
hooks_dir()
{
	dir=$(git -C "$1" rev-parse --git-path hooks) || return 1
	case $dir in
		/*)	;;
		*)	dir="$1/$dir" ;;	# relative: read from the repo
	esac
	# Only the default folder (.git/hooks) is ever created, never the one
	# of a core.hooksPath
	if [ ! -d "$dir" ] && [ -z "$(git -C "$1" config core.hooksPath)" ]
	then
		mkdir -p "$dir" || return 1
	fi
	absolute "$dir" || fail "hooks folder not found: $dir"
}

# Refuses a hooks folder outside the repo (shared core.hooksPath…)
check_inside_repo()
{
	common=$(absolute "$(git -C "$1" rev-parse --path-format=absolute \
		--git-common-dir)")
	top=$(absolute "$(git -C "$1" rev-parse --show-toplevel 2>/dev/null)")
	case $2/ in
		"$common"/*)	return 0 ;;
	esac
	if [ -n "$top" ]
	then
		case $2/ in
			"$top"/*)	return 0 ;;
		esac
	fi
	fail "this repo's hooks are in $2, outside the repo
(core.hooksPath). Add the line there by hand:
$LINE"
}

# ========================================================================== #
#  Extending the post-commit hook                                            #
# ========================================================================== #

# Name of a script's interpreter ("sh", "bash"…), empty without "#!"
interpreter()
{
	first=$(head -n 1 "$1")
	case $first in
		'#!'*)	;;
		*)		return 0 ;;
	esac
	set -- ${first#??}
	[ "${1##*/}" = env ] && shift
	printf '%s\n' "${1##*/}"
}

# A Python (or other) hook would be broken by a shell line
check_shell_script()
{
	case $(interpreter "$1") in
		""|sh|bash|zsh|dash|ksh)	return 0 ;;
	esac
	fail "$1 is not a shell script, I am not touching it.
Add the equivalent of this line to it by hand:
$LINE"
}

# Appends Bip's line at the end of the hook, or creates the hook
add_line()
{
	if [ ! -s "$1" ]
	then
		printf '#!/bin/sh\n' > "$1" || exit 1
	else
		check_shell_script "$1"
		# The file does not end with a newline: add one
		[ -n "$(tail -c 1 "$1")" ] && echo >> "$1"
		if grep -Eq '^[[:space:]]*(exit|exec)([[:space:]]|$)' "$1"
		then
			echo "Warning: $1 contains \"exit\" or \"exec\". If the script"
			echo "stops before its end, Bip's line will never run: move it"
			echo "higher up if needed."
		fi
	fi
	printf '%s\n%s\n' "$COMMENT" "$LINE" >> "$1" || exit 1
}

# ========================================================================== #
#  Main program                                                              #
# ========================================================================== #

[ $# -eq 1 ] || fail "usage: ./hook.sh ~/path/to/repo"
repo=$(expand_tilde "$1")
git -C "$repo" rev-parse --git-dir > /dev/null 2>&1 \
	|| fail "$repo is not a git repository"
dir=$(hooks_dir "$repo") || exit 1
check_inside_repo "$repo" "$dir"
file=$dir/post-commit
if [ -f "$file" ] && grep -qxF "$LINE" "$file"
then
	echo "Already hooked up: $file"
else
	add_line "$file"
	echo "Hooked up: $file"
fi
chmod +x "$file" || exit 1
