# Sports data provider decision

Decision date: 2026-09-03

## Recommendation

Use **Sportradar as the primary commercial candidate** and **SportsDataIO as the
comparison bid**. Do not bind firmware to either provider. Provider adapters live only
in the SportsTracker backend and emit the existing versioned `/v1/feed` contract.

Sportradar is the best functional fit currently documented for NFL, NHL, MLB, NBA,
soccer/MLS, NCAA football and NCAA basketball. Its league-specific APIs advertise
near-real-time scores/statistics and broad play-by-play coverage. It also offers a
30-day trial, simulation/replay tooling for several US leagues, and multi-sport custom
quotes.

SportsDataIO publishes useful OpenAPI specifications across the required US leagues and
soccer and may offer a more approachable commercial relationship. Its self-service
Discovery Lab is unsuitable for this product: it is next-day delayed, omits soccer,
has no SLA, and is not licensed for commercial redistribution. A real-time Leagues API
contract would require sales approval and negotiated licensing.

Stats Perform/Opta is an enterprise alternative if the product needs premium editorial
insights, international depth, or broadcast-grade storytelling. Its public material
documents strong live data and media use, but pricing and exact competition entitlements
require sales qualification.

## Required written answers before purchase

1. Does the license permit live scores, play-by-play and statistics on a dedicated
   consumer hardware display sold to end users?
2. Is display permitted in homes, bars, offices and other semi-public locations?
3. Are team and league names included? What separate rights are required for logos,
   colors, photos, marks and video?
4. Are cached/offline displays permitted, and for how long may data be retained?
5. May our backend normalize and redistribute only the selected user's subset to their
   authenticated device?
6. Which exact competitions and coverage tiers include NFL, NHL, MLB, NBA, MLS, NCAA
   football, men's basketball, women's basketball and hockey?
7. What are typical and guaranteed live latency, correction behavior and SLA?
8. Are play-by-play, injuries, lineups, standings, schedules and game-status changes in
   the quoted package?
9. Are editorial headlines or article summaries included? If not, what licensed news
   product is available?
10. What are request/push limits, overage rules, simulation access, support response,
    annual minimum, setup fees and multi-sport discounts?
11. What attribution must appear on the panel and packaging?
12. What happens to installed devices and cached data when the agreement terminates?

## Architecture consequences

- Scores/statistics and editorial news are separate licensing workstreams unless a
  signed contract explicitly bundles both.
- Team logos, league marks and photographs are not assumed to be included with data.
- The backend keeps provider IDs in a mapping table; devices retain SportsTracker IDs.
- Provider payloads are never forwarded directly to devices.
- The mock/replay harness remains part of CI so development and incident testing do not
  depend on live games or consume production quota.

## Trial acceptance test

Replay at least one complete event per league and measure event latency, ordering,
corrections, suspended/postponed states, overtime, intermission/halftime, finalization,
rate limiting and reconnect behavior. Verify every field displayed by the product and
run the result through the same `/v1/feed` validation used by the panel.
