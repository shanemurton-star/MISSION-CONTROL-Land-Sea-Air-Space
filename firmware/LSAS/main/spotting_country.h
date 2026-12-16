#pragma once
/* Offline callsign-allocation estimate, NOT QRZ, DXCC/award credit, verified
 * station location, or a map coordinate. Empty means unsupported/ambiguous.
 * Ordinary /P /M /QRP retain the home estimate; explicit operating prefixes
 * take precedence. /MM and /AM deliberately have no country estimate. */
const char *spotting_country_estimate(const char *call);
