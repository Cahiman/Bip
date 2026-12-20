#!/bin/sh
#
# test_hook.sh — Tests of hook.sh (run by make test).
#
# Everything happens in a temporary folder tests/tmp_hook_XXXXXX, with HOME
# redirected into it: neither your repos nor your real ~/.bip are touched.

LINE='mkdir -p "$HOME/.bip" && date +%s >> "$HOME/.bip/commits"'
# /bin/pwd: the path as stored on disk, the way git sees it (see hook.sh)
HOOK=$(cd "$(dirname "$0")/.." && /bin/pwd -P)/hook.sh
TMP=$(mktemp -d "$(dirname "$0")/tmp_hook_XXXXXX") || exit 1
TMP=$(cd "$TMP" && /bin/pwd -P)
export HOME="$TMP/home"
export GIT_CONFIG_NOSYSTEM=1		# git without the system config
# The project is a git repo itself: without this limit, git would find it
# by walking up from $TMP and "empty" would pass for a repo
export GIT_CEILING_DIRECTORIES="$TMP"
mkdir -p "$HOME"
checks=0
failures=0

# ========================================================================== #
#  Tools                                                                     #
# ========================================================================== #

# check "description" command…: counts a failure if the command fails
check()
{
	description=$1
	shift
	checks=$((checks + 1))
	if ! "$@"
	then
		echo "    FAILED: $description"
		failures=$((failures + 1))
	fi
}

# Succeeds if the command fails
fails()
{
	! "$@"
}

# Runs hook.sh; its output is kept in $TMP/output
hook_up()
{
	sh "$HOOK" "$@" > "$TMP/output" 2>&1
}

# Number of Bip lines in a hook
nb_lines()
{
	grep -cxF "$LINE" "$1"
}

# File $2 starts exactly with the content of $1
starts_with()
{
	head -c "$(wc -c < "$1")" "$2" | cmp -s - "$1"
}

# ========================================================================== #
#  Tests                                                                     #
# ========================================================================== #

test_new_repo()
{
	echo "  repo without a hook"
	git init -q "$TMP/new"
	f="$TMP/new/.git/hooks/post-commit"
	check "install" hook_up "$TMP/new"
	check "executable hook" [ -x "$f" ]
	check "starts with #!/bin/sh" [ "$(head -n 1 "$f")" = "#!/bin/sh" ]
	check "line present" [ "$(nb_lines "$f")" = 1 ]
	check "second install" hook_up "$TMP/new"
	check "no duplicate" [ "$(nb_lines "$f")" = 1 ]
}

test_existing_hook()
{
	echo "  existing hook, extended without being overwritten"
	git init -q "$TMP/old"
	f="$TMP/old/.git/hooks/post-commit"
	printf '#!/bin/bash\necho "my hook"\nmake lint' > "$f"	# no final \n
	chmod 644 "$f"
	cp "$f" "$TMP/original"
	check "install" hook_up "$TMP/old"
	check "old content intact" starts_with "$TMP/original" "$f"
	check "last line kept whole" grep -qx "make lint" "$f"
	check "Bip's line at the end" [ "$(tail -n 1 "$f")" = "$LINE" ]
	check "made executable" [ -x "$f" ]
	git init -q "$TMP/early_exit"
	printf '#!/bin/sh\nexit 0\n' > "$TMP/early_exit/.git/hooks/post-commit"
	check "hook with exit: installed" hook_up "$TMP/early_exit"
	check "hook with exit: warned" grep -q "Warning" "$TMP/output"
}

test_paths()
{
	echo "  paths: ~, subfolder, spaces"
	repo="$HOME/my projects/app"
	git init -q "$repo"
	mkdir -p "$repo/src/lib"
	check "~ expanded" hook_up "~/my projects/app"
	check "hook in .git/hooks" \
		[ "$(nb_lines "$repo/.git/hooks/post-commit")" = 1 ]
	check "from a subfolder" hook_up "$repo/src/lib"
	check "nothing created in the subfolder" [ ! -e "$repo/src/lib/.git" ]
	check "still a single line" \
		[ "$(nb_lines "$repo/.git/hooks/post-commit")" = 1 ]
	git init -q "$TMP/CaseRepo"
	if [ -d "$TMP/caserepo" ]	# only on a case-insensitive disk (macOS)
	then
		check "path typed in another case" hook_up "$TMP/caserepo"
		check "hook in the real folder" \
			[ "$(nb_lines "$TMP/CaseRepo/.git/hooks/post-commit")" = 1 ]
	fi
}

test_refusals()
{
	echo "  refusals: not a repo, non-shell hook, hooks outside the repo"
	mkdir -p "$TMP/empty"
	check "folder without git refused" fails hook_up "$TMP/empty"
	check "nothing created in it" [ ! -e "$TMP/empty/.git" ]
	check "missing folder refused" fails hook_up "$TMP/missing"
	git init -q "$TMP/python"
	f="$TMP/python/.git/hooks/post-commit"
	printf '#!/usr/bin/env python3\nprint("hi")\n' > "$f"
	cp "$f" "$TMP/original_py"
	check "Python hook refused" fails hook_up "$TMP/python"
	check "Python hook intact" cmp -s "$f" "$TMP/original_py"
	git init -q "$TMP/shared"
	mkdir -p "$TMP/shared_hooks"
	git -C "$TMP/shared" config core.hooksPath "$TMP/shared_hooks"
	check "hooks outside the repo refused" fails hook_up "$TMP/shared"
	check "nothing written outside the repo" \
		[ ! -e "$TMP/shared_hooks/post-commit" ]
	git init -q "$TMP/inside"
	mkdir -p "$TMP/inside/.githooks"
	git -C "$TMP/inside" config core.hooksPath .githooks
	check "core.hooksPath inside the repo accepted" hook_up "$TMP/inside"
	check "hook in .githooks" \
		[ "$(nb_lines "$TMP/inside/.githooks/post-commit")" = 1 ]
}

# A commit in the repo writes the time to $HOME/.bip/commits
commit()
{
	git -C "$TMP/commit" -c user.name=Test -c user.email=test@example.invalid \
		commit -q --allow-empty -m "$1"
}

test_real_commit()
{
	echo "  real commits write to ~/.bip/commits"
	git init -q "$TMP/commit"
	hook_up "$TMP/commit"
	check "first commit" commit one
	check "one line" [ "$(wc -l < "$HOME/.bip/commits" | tr -d ' ')" = 1 ]
	check "it is a time" grep -qxE '[0-9]{10,}' "$HOME/.bip/commits"
	check "second commit" commit two
	check "two lines" [ "$(wc -l < "$HOME/.bip/commits" | tr -d ' ')" = 2 ]
}

test_new_repo
test_existing_hook
test_paths
test_refusals
test_real_commit
echo "hook.sh: $checks checks, $failures failure(s)"
if [ "$failures" -ne 0 ]
then
	echo "Folder kept for investigation: $TMP"
	exit 1
fi
rm -rf "$TMP"
