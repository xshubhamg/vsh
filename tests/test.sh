#!/bin/sh

set -u

shell=${1:-./vsh}
tmp=${TMPDIR:-/tmp}/vsh-test-$$
failures=0
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT

fail() {
  printf 'FAIL: %s\n' "$1" >&2
  failures=$((failures + 1))
}

assert_contains() {
  case "$1" in
    *"$2"*) ;;
    *) fail "$3" ;;
  esac
}

assert_not_contains() {
  case "$1" in
    *"$2"*) fail "$3" ;;
  esac
}

output=$(printf 'echo successful\n' | "$shell" 2>&1)
assert_contains "$output" 'successful' 'successful command output is missing'

output=$(printf '\n\techo after-blank\n' | "$shell" 2>&1)
assert_contains "$output" 'after-blank' 'blank input should be ignored'

output=$(printf 'echo one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen\n' | "$shell" 2>&1)
assert_contains "$output" 'one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen' 'many arguments were not passed intact'

output=$(printf 'printf "<%%s>\\n" "a b" '\''c d'\''\n' | "$shell" 2>&1)
assert_contains "$output" '<a b>' 'double quotes were not grouped'
assert_contains "$output" '<c d>' 'single quotes were not grouped'

output=$(printf 'printf "<%%s>\\n" ""\n' | "$shell" 2>&1)
assert_contains "$output" '<>' 'empty quoted argument was dropped'

output=$(printf 'echo a\\ b\n' | "$shell" 2>&1)
assert_contains "$output" 'a b' 'backslash escape outside quotes failed'

output=$(printf 'vsh-command-that-does-not-exist\necho after-failure\n' | "$shell" 2>&1)
assert_contains "$output" 'after-failure' 'shell stopped after a missing command'
assert_contains "$output" 'vsh-command-that-does-not-exist' 'missing command was not reported'

output=$(printf '/etc\necho after-directory\n' | "$shell" 2>&1)
assert_contains "$output" 'after-directory' 'shell stopped after an invalid executable path'

output=$(printf 'echo "unterminated\necho after-quote\n' | "$shell" 2>&1)
assert_contains "$output" 'syntax error' 'unterminated quote was not reported'
assert_contains "$output" 'after-quote' 'shell stopped after a syntax error'

output=$(printf 'echo before # comment\n' | "$shell" 2>&1)
assert_contains "$output" 'before' 'comment line was not executed'
assert_not_contains "$output" 'comment' 'comment text leaked into the command'

output=$(printf 'echo after-comment\n' | "$shell" 2>&1)
assert_contains "$output" 'after-comment' 'shell stopped after a comment line'

output=$(printf 'pwd\ncd /tmp\npwd\ntype echo\ntrue && echo and-ok\nfalse || echo or-ok\nfalse && echo should-not-run\n' | "$shell" 2>&1)
assert_contains "$output" '/tmp' 'cd/pwd did not change directory'
assert_contains "$output" 'echo: builtin' 'type did not find a builtin'
assert_contains "$output" 'and-ok' '&& did not run after success'
assert_contains "$output" 'or-ok' '|| did not run after failure'
assert_not_contains "$output" 'should-not-run' '&& ran after failure'

output=$(printf 'printf "a\\nb\\n" | wc -l\n' | "$shell" 2>&1)
assert_contains "$output" '2' 'pipeline output was not passed to the next command'

output=$(printf 'echo first > %s/file\necho second >> %s/file\ncat < %s/file\nwc -l < %s/file\n' "$tmp" "$tmp" "$tmp" "$tmp" | "$shell" 2>&1)
assert_contains "$output" 'first' 'output redirection failed'
assert_contains "$output" 'second' 'append redirection failed'
assert_contains "$output" '2' 'input redirection failed'

output=$(printf 'echo one; echo two\necho three\n' | "$shell" 2>&1)
assert_contains "$output" 'one' 'semicolon list stopped early'
assert_contains "$output" 'two' 'semicolon list stopped early'
assert_contains "$output" 'three' 'semicolon list stopped early'

long=$(printf '%01000d' 0)
output=$(printf 'echo %s\n' "$long" | "$shell" 2>&1)
assert_contains "$output" "$long" 'long input line was truncated'

output=$(printf 'cat < %s/missing\necho after-redirect-error\n' "$tmp" | "$shell" 2>&1)
assert_contains "$output" 'after-redirect-error' 'shell stopped after a redirection error'

if [ "$failures" -ne 0 ]; then
  printf '%s test(s) failed\n' "$failures" >&2
  exit 1
fi

printf 'All tests passed\n'
