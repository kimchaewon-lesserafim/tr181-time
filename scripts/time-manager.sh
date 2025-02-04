#!/bin/sh

. /usr/lib/amx/scripts/amx_init_functions.sh

name="time-manager"
datamodel_root="Time"

case $1 in
    boot)
        process_boot ${name} -D
        ;;
    start)
        process_start ${name} -D
        ;;
    stop)
        process_stop ${name}
        ;;
    shutdown)
        process_shutdown ${name}
        ;;
    restart)
        $0 stop
        $0 start
        ;;
    debuginfo)
        LIBDEBUG=/usr/lib/debuginfo/debug_functions.sh

        if [ ! -f "$LIBDEBUG" ]; then
            echo "No debug library found : $LIBDEBUG"
            exit 1
        fi

        . $LIBDEBUG

        show_title "Chrony debug"
        show_cmd cat /etc/chrony/chrony.conf
        show_cmd cat /var/etc/chrony.conf

        for source in /var/chrony/source/*; do
            show_cmd cat "$source"
        done

        show_cmd chronyc -n tracking
        show_cmd chronyc -n sources
        show_cmd chronyc -n sourcestats
        show_cmd chronyc -n selectdata
        show_cmd chronyc -n activity
        show_cmd chronyc -n ntpdata

        process_debug_info ${datamodel_root}
        ;;
    *)
        echo "Usage : $0 [start|boot|stop|shutdown|debuginfo|restart]"
        ;;
esac
