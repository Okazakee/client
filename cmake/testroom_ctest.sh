#!/bin/sh
# CTest helper for the testroom harness.
#
# usage: testroom_ctest.sh <runner> [runner args...]
#
# The testroom harness lives in its own repository (TESTROOM_HARNESS).  A
# checkout may predate the CI runner or be absent; skip (CTest SKIP_RETURN_CODE
# 77) instead of failing, so the client test suite stays usable for everyone.
runner=$1
if [ -z "$runner" ]; then
    echo "testroom: no runner given" >&2
    exit 77
fi
shift
if [ ! -f "$runner" ]; then
    echo "testroom: harness runner not found: $runner (skipped)" >&2
    exit 77
fi
exec bash "$runner" "$@"
