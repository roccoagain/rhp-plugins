#!/bin/bash
# Installs every plugin with its own install.sh, one after another. Close your DAW first, or restart it afterwards.
cd "$(dirname "$0")/../.." || exit 1; BAD=0
for S in */install.sh; do "$S" > /tmp/install_all.$$ 2>&1 && grep Installed /tmp/install_all.$$ || { echo "FAILED ${S%%/*}"; tail -5 /tmp/install_all.$$; BAD=1; }; done; rm -f /tmp/install_all.$$; exit $BAD
