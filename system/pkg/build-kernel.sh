# build-kernel.sh OUTDIR IMG BUILDNO : (needs bsdtar + q78-mkpkg) linux-q78 package from mainline/k/out
set -e; D=$(mktemp -d); O=/h/mainline/k/out; K=$(ls $O/modules/lib/modules); mkdir -p $D/usr/lib/q78 $D/usr/lib/modules
cp -r $O/modules/lib/modules/$K $D/usr/lib/modules/; rm -f $D/usr/lib/modules/$K/modules.{alias,dep,symbols,softdep,devname,weakdep}* $D/usr/lib/modules/$K/modules.*.bin; find $D/usr/lib -type d -exec chmod 755 {} +; find $D/usr/lib -type f -exec chmod 644 {} +
install -m644 $2 $D/usr/lib/q78/boot.img; echo $K > $D/usr/lib/q78/kernel-version
q78-mkpkg linux-q78 "${K%-q78}.$3" $D $1 "Public Linux kernel ${K%-q78} with the Q78 tablet's drivers" install=/h/a64/pkg/linux-q78.install depend=q78-tablet depend=kmod
