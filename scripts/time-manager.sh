#!/bin/sh
[ -f /etc/environment ] && source /etc/environment
ulimit -c ${ULIMIT_CONFIGURATION:-0}

case $1 in
    start|boot)
        time-manager -D
        ;;
    stop)
        if [ -f /var/run/time-manager.pid ]; then
            kill `cat /var/run/time-manager.pid`
        fi
        ;;
    debuginfo)
	ubus-cli "Time.?"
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
