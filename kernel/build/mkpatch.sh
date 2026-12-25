# make q78.patch (public base -> tablet tree), sources only
set -e; cd /k; rm -f /u/q78.patch; diff -rqN base cur -x .config -x .config.old -x generated -x include-prefixes 2>/dev/null | sed -n 's/^Files base\/\(.*\) and cur.*/\1/p' > /tmp/l || true
while read -r f; do
 if [ -e "base/$f" ]; then [ -e "cur/$f" ] && echo "$f"; else case $f in drivers/misc/mediatek/*|*q78*) ;; *mt6735*|*mt6328*|*mt6737*|*s6d78a0*) echo "$f";; esac; fi; done < /tmp/l | sort > /tmp/sel
while read -r f; do diff -uN --label "a/$f" --label "b/$f" "base/$f" "cur/$f" >> /u/q78.patch || true; done < /tmp/sel
wc -l /tmp/sel /u/q78.patch; grep -E "^(\+\+\+|---) .*(dtb|\.o|\.s)$" /u/q78.patch || true
for t in new v74; do echo "== $t $(sed -n 's/^VERSION = //p;s/^PATCHLEVEL = //p;s/^SUBLEVEL = //p' $t/Makefile | head -3 | tr '\n' .)"; (cd $t; patch -p1 --dry-run -F2 < /u/q78.patch > /tmp/o 2>&1; echo "rc $? ok $(grep -c "^checking" /tmp/o)"; grep -E "FAILED|malformed|already|can.t find|Reversed|fuzz|ignored" /tmp/o | head -30); done
