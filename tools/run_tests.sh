#!/bin/sh
# Run the Slonk automation tests headless: tools/run_tests.py, which says what it takes (this is its name of before).
#
#   tools/run_tests.sh              # every test under "Slonk."
#   tools/run_tests.sh --quick      # those that take a second or two at the most
#   tools/run_tests.sh Slonk.Fleet  # a prefix
exec python3 "$(dirname "$0")/run_tests.py" "$@"
