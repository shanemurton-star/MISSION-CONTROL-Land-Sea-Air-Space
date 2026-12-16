#include "spotting_country.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
  const struct {
    const char *call, *country;
  } cases[] = {{"K8ABC", "United States"},
               {"  dl2xyz ", "Germany"},
               {"JA1ABC", "Japan"},
               {"VE3ABC", "Canada"},
               {"G3XYZ", "United Kingdom"},
               {"EA7JXH", "Spain"},
               {"ZL1ABC", "New Zealand"},
               {"W4XYZ/P", "United States"},
               {"K8ABC/MM", ""},
               {"K8ABC/AM", ""},
               {"K8ABC/ZZ", ""},
               {"F/K8ABC", "France"},
               {"K8ABC/EA8", "Spain"},
               {"K8ABC/P/QRP", ""},
               {"K8ABC/QRP", "United States"},
               {"N0MISSING", "United States"},
               {"9Z1TEST", ""},
               {"B0TEST", ""},
               {"XX1ABC", ""},
               {"", ""},
               {NULL, ""},
               {"12345", ""},
               {"DL2XYZ-9", "Germany"}};
  for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
    const char *actual = spotting_country_estimate(cases[i].call);
    if (strcmp(actual, cases[i].country))
      fprintf(stderr, "case %u: %s => %s expected %s\n", i,
              cases[i].call ? cases[i].call : "NULL", actual, cases[i].country);
    assert(!strcmp(actual, cases[i].country));
  }
  puts("Country estimates PASS: common allocations, normalization, portable "
       "precedence, unknowns, maritime/air mobile and ambiguous calls.");
}
