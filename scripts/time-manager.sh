#!/bin/sh

case $1 in
    start|boot)
	amxrt -D /etc/amx/time-plugin/time-plugin.odl
        ;;
    stop)
        if [ -f /var/run/time-plugin.pid ]; then
            kill `cat /var/run/time-plugin.pid`
        fi
        ;;
    debuginfo)
	echo "TODO debuginfo"
        ;;
    restart)
        $0 stop
        $0 start
        ;;
    log)
	echo "TODO log tr181 time plugin plugin"
	;;
    *)
        echo "Usage : $0 [start|boot|stop|debuginfo|log]"
        ;;
esac
