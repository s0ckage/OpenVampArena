/* SPDX-License-Identifier: GPL-2.0-or-later */
static int OVA_ValidLauncherAddress( const char *address, size_t capacity ) {
	const char *host = address, *end, *port;
	unsigned int number = 0;
	const int bracketed = *host == '[';

	if ( strlen( address ) >= capacity ) return 0;
	if ( bracketed ) {
		host++;
		end = strchr( host, ']' );
		if ( !end || end[1] != ':' ) return 0;
		port = end + 2;
	} else {
		end = strchr( host, ':' );
		if ( !end ) return 0;
		port = end + 1;
	}
	if ( end == host || !*port ) return 0;
	for ( ; host < end; host++ ) {
		const char c = *host;
		if ( ( c >= '0' && c <= '9' ) || c == '.' ) continue;
		if ( bracketed ) {
			if ( c == ':' || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' ) ) continue;
		} else if ( c == '-' || ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) ) continue;
		return 0;
	}
	for ( ; *port; port++ ) {
		if ( *port < '0' || *port > '9' ) return 0;
		number = number * 10 + ( *port - '0' );
		if ( number > 65535 ) return 0;
	}
	return number > 0;
}
