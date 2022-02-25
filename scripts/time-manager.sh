#!/bin/sh
ulimit -c unlimited

case $1 in
    start|boot)
	amxrt -D /etc/amx/time-manager/time-manager.odl
        ;;
    stop)
        if [ -f /var/run/time-manager.pid ]; then
            kill `cat /var/run/time-manager.pid`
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
