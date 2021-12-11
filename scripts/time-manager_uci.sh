#!/bin/sh

#TODO: Replace with valid import once changes to chrony package done

CONFIGFILE=/var/etc/chrony.conf
INCLUDEFILE=/etc/chrony/chrony.conf

handle_source() {
	local cfg=$1 sourcetype=$2 hostname minpoll maxpoll iburst

	hostname=$NTP_SOURCE_HOSTNAME
	[ -z "$hostname" ] && config_get hostname "$cfg" hostname
	[ -z "$hostname" ] && return
	config_get minpoll "$cfg" minpoll
	config_get maxpoll "$cfg" maxpoll
	config_get_bool iburst "$cfg" iburst 0
	echo $(
		echo $sourcetype $hostname
		[ -n "$minpoll" ] && echo minpoll $minpoll
		[ -n "$maxpoll" ] && echo maxpoll $maxpoll
		[ "$iburst" = "1" ] && echo iburst
	)
}

device_to_interface_convert(){
  local intf=$2 __tmp
  __tmp=$(eval $(echo "ubus call network.interface dump | jsonfilter -e '@.interface[@.device=\"$intf\"].interface'"))
  export "$1=$__tmp"
  return 0
}

handle_allow() {
	local cfg=$1 iface device wan_iface wan6_iface subnet subnets subnets6

	network_find_wan wan_iface true
	network_find_wan6 wan6_iface true
	config_get device "$cfg" interface
	device_to_interface_convert iface device

	if [ "$wan_iface" = "$iface" ]; then
		echo allow 0/0
	elif [ "$wan6_iface" = "$iface" ]; then
		echo allow ::/0
	else
		network_get_subnets subnets $iface || \
			network_get_subnets subnets6 $iface || continue
		for subnet in $subnets $subnets6; do
			echo allow $subnet
		done
	fi
}

handle_makestep() {
	local cfg=$1 threshold limit

	config_get threshold "$cfg" threshold
	config_get limit "$cfg" limit
	[ -z "$threshold" -o -z "$limit" ] && return
	echo makestep $threshold $limit
}

reload_uci_config() {
  . /lib/functions.sh
	. /lib/functions/network.sh

	config_load chrony
	mkdir -p $(dirname $CONFIGFILE)

	(
		echo include $INCLUDEFILE
		config_foreach handle_source server server
		config_foreach handle_source pool pool
		config_foreach handle_source peer peer
		config_foreach handle_allow allow
		config_foreach handle_makestep makestep
	) > $CONFIGFILE
}


case $1 in
    chronyd_uci_reload)
        reload_uci_config
        ;;

    *)
        echo "Usage : $0 [chronyd_uci_reload]"
        ;;
esac