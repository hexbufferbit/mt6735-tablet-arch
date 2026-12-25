o=$1; T=$(runuser -u tablet -- env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 sh -c "rm -f /tmp/s_$o.jpg; grim -t jpeg -q 60 -s 0.5 /tmp/s_$o.jpg")
