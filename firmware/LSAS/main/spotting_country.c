#include "spotting_country.h"
#include "spotting_model.h"
#include <ctype.h>
#include <string.h>
/* Small allocation lookup based on the application's existing Signal Reach
 * indicative labels. Allocation reference: ITU Appendix 42 (GLAD call signs),
 * https://www.itu.int/gladapp/Allocation/CallSigns . This is intentionally not
 * an exhaustive DXCC exception database. No external data file/dependency. */
typedef struct {
  const char *prefix, *country;
} allocation_t;
static const allocation_t allocations[] = {
    {"2E", "United Kingdom"}, {"4X", "Israel"},        {"4Z", "Israel"},
    {"9A", "Croatia"},        {"CN", "Morocco"},       {"CT", "Portugal"},
    {"EA", "Spain"},          {"EB", "Spain"},         {"EC", "Spain"},
    {"ED", "Spain"},          {"EE", "Spain"},         {"EF", "Spain"},
    {"EG", "Spain"},          {"EH", "Spain"},         {"EI", "Ireland"},
    {"E7", "Bosnia-Herz."},   {"ES", "Estonia"},       {"F", "France"},
    {"G", "United Kingdom"},  {"M", "United Kingdom"}, {"HA", "Hungary"},
    {"HB", "Switzerland"},    {"HL", "South Korea"},   {"I", "Italy"},
    {"K", "United States"},   {"N", "United States"},  {"W", "United States"},
    {"LA", "Norway"},         {"LU", "Argentina"},     {"LX", "Luxembourg"},
    {"LY", "Lithuania"},      {"LZ", "Bulgaria"},      {"OE", "Austria"},
    {"OH", "Finland"},        {"OK", "Czechia"},       {"OM", "Slovakia"},
    {"ON", "Belgium"},        {"OZ", "Denmark"},       {"SM", "Sweden"},
    {"SP", "Poland"},         {"SU", "Egypt"},         {"SV", "Greece"},
    {"S5", "Slovenia"},       {"TA", "Turkey"},        {"TF", "Iceland"},
    {"TI", "Costa Rica"},     {"UR", "Ukraine"},       {"VA", "Canada"},
    {"VE", "Canada"},         {"VO", "Canada"},        {"VY", "Canada"},
    {"VK", "Australia"},      {"VU", "India"},         {"V5", "Namibia"},
    {"XE", "Mexico"},         {"YL", "Latvia"},        {"YO", "Romania"},
    {"YU", "Serbia"},         {"ZL", "New Zealand"},   {"ZS", "South Africa"},
    {"CE", "Chile"}};
static const char *allocation(const char *s) {
  size_t n = strlen(s);
  if (!n)
    return "";
  /* One-letter series require an actual numeral, or their two-letter series
   * must be owned by the same administration. Never turn unknown AX/etc into
   * US. */
  if (n >= 2) {
    if (s[0] == 'A' && s[1] >= 'A' && s[1] <= 'L')
      return "United States";
    if (s[0] == 'D' && s[1] >= 'A' && s[1] <= 'R')
      return "Germany";
    if (s[0] == 'J' && s[1] >= 'A' && s[1] <= 'S')
      return "Japan";
    if (s[0] == 'B' && s[1] >= 'A' && s[1] <= 'G')
      return "China";
    if (s[0] == 'P' && s[1] >= 'A' && s[1] <= 'I')
      return "Netherlands";
    if (s[0] == 'P' && s[1] >= 'P' && s[1] <= 'Y')
      return "Brazil";
    if ((s[0] == 'R' &&
         (isalpha((unsigned char)s[1]) || isdigit((unsigned char)s[1]))) ||
        (s[0] == 'U' && s[1] >= 'A' && s[1] <= 'I'))
      return "Russia";
  }
  for (unsigned i = 0; i < sizeof(allocations) / sizeof(*allocations); i++) {
    size_t k = strlen(allocations[i].prefix);
    if (!strncmp(s, allocations[i].prefix, k) &&
        (k > 1 || n == 1 ||
         (n > 1 &&
          (isdigit((unsigned char)s[1]) || isalpha((unsigned char)s[1])))))
      return allocations[i].country;
  }
  return "";
}
const char *spotting_country_estimate(const char *call) {
  char normalized[20];
  if (!sp_call(normalized, call))
    return "";
  char *slash = strchr(normalized, '/');
  if (!slash)
    return allocation(normalized);
  if (strchr(slash + 1, '/'))
    return ""; /* Ambiguous multi-part calls. */
  *slash++ = 0;
  if (!strcmp(slash, "MM") || !strcmp(slash, "AM"))
    return "";
  if (!strcmp(slash, "P") || !strcmp(slash, "M") || !strcmp(slash, "QRP") ||
      (strlen(slash) == 1 && isdigit((unsigned char)slash[0])))
    return allocation(normalized);
  /* A short leading/trailing operating prefix may identify the visited
   * administration. Unknown prefixes don't fall back to the home country. */
  if (strlen(normalized) <= 4 && strlen(slash) > 4)
    return allocation(normalized);
  if (strlen(slash) <= 4 && strlen(normalized) > 4)
    return allocation(slash);
  return "";
}
