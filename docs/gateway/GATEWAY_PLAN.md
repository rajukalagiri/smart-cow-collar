# Koratla Smart Cow Collar — Gateway Plan

**Collar → ESP32 gateways → Pi → dashboard**

- **Status: PLAN ONLY.** Nothing in this document is built, tested, or verified. It is the design for the data chain that carries collar data from the cows to a screen. No gateway code, Pi code, or dashboard code exists yet.
- **Date:** 2026-12-03. **Version:** v1.
- **Scope:** this plan covers only the data chain. The collar firmware (v4.4-fw-3) and PCB (v4.4) are done and separate. The Keil build, the shed Zigbee sensors, and the dairy app's herd-management features are explicitly out of scope (§12).
- **Companion diagram:** `architecture.png` in this folder.

## 0. What exists today, and what does not

| Piece | State |
|---|---|
| Collar firmware v4.4-fw-3 | Built and host-tested. Broadcasts a 19-byte BLE advert every 10 s (see §2). No board exists yet, no Keil build, no cows yet, ordering on hold. |
| Shed Pi hub | Planned in the smart-shed guide: Pi 5 running Zigbee2MQTT + Mosquitto + Node-RED + Home Assistant + InfluxDB + Grafana in Docker. Built for Zigbee shed sensors (temperature, humidity, air), not for collars. MQTT topic root `koratla/...` already defined. |
| Dairy app | Has a "Sensors & collars" tab label only. No live data comes into it. |
| ESP32 gateway code | Does not exist. |
| Pi collar processing (dedup, storage, rollups, alerts) | Does not exist. |
| Collar dashboard | Does not exist. |

Two facts from the firmware shape this whole plan:

1. **The collar has no store-and-forward.** If no gateway hears an advert, that minute is lost forever. The firmware notes assume ~12 barn gateways; this plan sizes to that assumption (§6).
2. **The classifier runs on the collar, not on the Pi.** The gateway only forwards per-minute summaries (eat/rumination/rest/walk seconds). The Pi never sees raw accelerometer data and never runs the classifier.

Two more facts that limit what this plan may promise:

- **Classifier targets are NOT met.** Rotated held-out test: 83% rumination recall, 64% worst 5% of cows, against targets of 85% and 75%. Treat per-cow rumination numbers as indicative until real-cow field data improves the model.
- **The heat rule is UNTESTED.** No heat or calving alert may ship until labelled real-cow data exists (§4.4). Any dashboard that shows a heat alert before then would be guessing.

## 1. Architecture overview

```
Cow collar (v4.4)                ESP32 gateway (x12, PoE)          Pi 5 hub (shed plan, reused)
┌──────────────────┐   BLE      ┌──────────────────────┐   Ethernet  ┌─────────────────────────────────┐
│ Classifier on    │  advert    │ Scan, filter by      │   + MQTT    │ Mosquitto → Python ingester    │
│ the collar       │  every 10s │ company ID, parse    │   QoS 1     │  (dedup, store) → InfluxDB     │
│ 12-byte payload  │ ────────▶  │ 12-byte payload,     │ ─────────▶  │  → daily rollups → Grafana     │
│ per minute       │  (no conn.)│ attach gateway ID,   │             │  → REST bridge → dairy app     │
│                  │            │ RSSI, timestamp      │             │  → Telegram alerts             │
└──────────────────┘            └──────────────────────┘             └─────────────────────────────────┘
```

One paragraph per hop:

- **Collar → gateway (§2).** The collar shouts; it never listens. Every 10 s it broadcasts a 19-byte Bluetooth advert with that minute's summary. Gateways only listen — no Bluetooth connection is ever made. A collar is heard by every gateway in range, typically 2 or more.
- **Gateway → Pi (§3).** Each gateway is a small ESP32 board with wired Ethernet, powered over the same cable (PoE). It parses each advert and publishes it to the Pi over MQTT. The steel barn makes Wi-Fi unreliable, so wired Ethernet is the pick; Wi-Fi is the fallback.
- **Pi processing (§4).** Mosquitto (already in the shed plan) receives the messages. A small Python service deduplicates them — the same advert arrives from several gateways and is stored exactly once — writes one clean per-cow per-minute record to InfluxDB (already in the shed plan), rolls minutes into daily totals, and raises alerts.
- **Dashboard (§5).** Grafana (already in the shed plan) shows per-cow rumination and eating, a herd overview, and alerts. A daily summary is bridged into the dairy app's "Sensors & collars" tab. Live per-minute data stays in Grafana; the app shows daily summaries and alerts only.

![Architecture](architecture.png)

## 2. Collar → gateway: Bluetooth scanning

### 2.1 What the collar sends (the contract — verified from `v4.4-firmware/src/payload.h`)

- **Advert:** 19 bytes, non-connectable, every 10 s (`COLLAR_ADV_INTERVAL_DEF_MS = 10000`). Flags `02 01 06`, then manufacturer data: company ID + 12-byte payload. 12 bytes of the 31-byte advert remain spare.
- **Company ID: 0xFFFF — Bluetooth SIG test/reserved value, TEST ONLY.** A production collar MUST use a manufacturer-registered company ID. Do not ship 0xFFFF (§10, decision 1).
- **12-byte payload:**

| Byte | Field | Notes |
|---|---|---|
| 0 | Eat seconds | Per minute, 0–60 |
| 1 | Rumination seconds | Per minute, 0–60 |
| 2 | Rest seconds | Per minute, 0–60 |
| 3 | Walk seconds | Per minute, 0–60 |
| 4–6 | Posture X / Y / Z | int8 × 0.01 g |
| 7 | Activity | Mean VeDBA in 4 mg steps, 0–1,020 mg, saturates at 255 |
| 8 | Temperature | int8 °C, sensor reading, **trend-only** — uncalibrated offset up to ±15 °C. Record it; never alert on it. |
| 9 | Battery | 10 mV steps above 2.5 V |
| 10–11 | Sequence | 2 bytes, little-endian. A minute counter (increments once per minute; +1,440 per day). Wraps at 65,536, about every 45 days. |

### 2.2 How the gateway scans

- **Continuous scanning:** scan interval 100 ms, scan window 100 ms (100% duty). A gateway that sleeps between scans would miss adverts; the gateway is mains/PoE-powered, so there is no power reason to duty-cycle it.
- **Filter first, parse second:** accept only adverts whose manufacturer data carries our company ID (0xFFFF during bench testing, the real ID in production). Everything else (phones, earphones, other BLE devices) is ignored before parsing.
- **No connection, ever.** The collar advertises non-connectable. The gateway never connects, never pairs, never writes to the collar. If a future firmware makes the collar connectable, the gateway design does not change — it still only listens.
- **What the gateway attaches to every record it forwards:** its own gateway ID, the RSSI (signal strength, for coverage diagnostics), and its own timestamp (the collar has no wall clock — its sequence is a minute counter, not a time).

### 2.3 Collar identity — DECIDED 2026-12-03 (Raju)

Each collar has a fixed **collar ID** (2 bytes, 0–65,535; in practice 1–300, one per device). The ID is set at the factory through the collar's existing UART calibration interface, stored in the collar's flash, and broadcast in every advert — so the gateway and the Pi identify a collar by its ID, never by its Bluetooth address. The ID is also printed on the collar's case so a worker can match a physical collar to its number.

Implementation (firmware change, not yet built): the 12-byte payload is full, so the ID goes in the manufacturer data as 2 extra bytes — the advert grows from 19 to 21 bytes (still inside the 31-byte limit; `PAYLOAD_ADV_DATA_LEN` must be changed explicitly, per `payload.h`). The Bluetooth address is then only the radio address and may rotate without breaking anything.

**Cow assignment lives on the Pi, not in the collar.** The Pi (and the dairy app) hold a mapping table: collar ID → cow. When a collar moves to another cow, the mapping is changed in the app — the collar itself is never re-flashed. The ID stays with the device for its life.

### 2.4 Traffic the gateway must handle (verified arithmetic, not estimates)

- 200 collars × 1 advert per 10 s = 20 adverts per second across the farm. A single gateway hears only the collars in its range — roughly 10–30 collars, i.e. 1–3 adverts per second. Trivial for an ESP32.
- After dedup on the Pi: 200 collars × 1 record per minute = 200 records per minute, 12,000 per day. At 300 collars: 18,000 per day. Trivial for InfluxDB.

## 3. Gateway → Pi: transport

### 3.1 The pick: wired Ethernet + MQTT, gateway powered by PoE

**Decision (under Raju's delegation): wired Ethernet with PoE is the transport. Wi-Fi is the runner-up, kept as a fallback.**

Reasoning:

- **The barn is steel.** The shed guide already learned this lesson: Barn B alone is 54 m of steel, and it uses two separate Zigbee networks, one per barn, for that reason. Wi-Fi through steel, across 54 m, with 200 cows (bodies of water) in the way, is the same risk in a different radio. A gateway whose backhaul drops is a gateway that loses minutes — and the collar has no store-and-forward to cover for it.
- **The shed guide already runs wired Ethernet between barns.** The Pi lives outside the barn air; Ethernet is the established backhaul. The collar gateways ride the same cable plant.
- **PoE solves power and data with one cable.** One Ethernet cable per gateway carries both. No mains adapters in barn air (dusty, humid, ammoniacal — the shed guide's words), no separate power runs, no batteries to change on 12 gateways.
- **The hardware is ordinary:** an ESP32 board with a LAN8720 Ethernet PHY, PoE-powered (e.g. WT32-ETH01 or Olimex ESP32-PoE — board type only; price to be quoted). The ESP32 runs Bluetooth scanning and Ethernet at the same time; they are separate peripherals and do not conflict.

**Runner-up: Wi-Fi + MQTT.** Cheaper per gateway (plain ESP32 board, no Ethernet PHY, no PoE switch) and simpler to install. Kept as the fallback for the bench pilot and for any gateway that ends up close to the Pi with clear line-of-sight. It is not the pick because a Wi-Fi dropout in a steel barn silently loses collar minutes, and the collar cannot re-send them.

### 3.2 MQTT topic design (follows the shed guide's `koratla/...` root)

| Topic | Publisher | Content | QoS / retained |
|---|---|---|---|
| `koratla/collar/<mac>/minute` | Gateway | One parsed minute record (JSON): MAC, sequence, eat/rumination/rest/walk seconds, posture, activity, battery, temperature, RSSI, gateway ID, timestamp | QoS 1, not retained |
| `koratla/gateway/<id>/status` | Gateway | Heartbeat every 60 s: online, uptime, adverts heard in the last minute, MQTT connected, free heap | QoS 1, retained |
| `koratla/collar/alert` | Pi ingester | Alerts (low rumination, collar offline, low battery). Matches the shed guide's `koratla/+/alert` wildcard, so the existing Telegram alert flow can pick them up. | QoS 1, not retained |

QoS 1 (at-least-once) is the right level: a duplicate delivery is harmless because the ingester deduplicates (§4.1), while QoS 0 would silently lose records. QoS 2 is unnecessary overhead for data that is re-sent every 10 s anyway.

### 3.3 When the Pi is unreachable — offline buffering and its honest limits

- **The gateway buffers in flash (LittleFS), not RAM.** The ESP32 has little free RAM once Bluetooth and Ethernet are running; RAM holds only a few minutes. Flash holds far more.
- **Buffer per unique minute, not per advert.** The gateway deduplicates locally first (same collar ID + sequence heard 6 times per minute → one buffered record), so the buffer fills slowly.
- **Estimate (labelled):** at ~40 bytes per buffered record and ~1 MB of flash set aside, a gateway holds roughly 25,000 records. A gateway hearing ~15 collars buffers ~15 records per minute, so the buffer covers roughly a day of Pi outage. This is an estimate to be sized in the build; the exact number depends on the flash partition chosen.
- **On reconnect:** the gateway replays buffered records oldest-first, then resumes live publishing. If the buffer fills, oldest records are dropped and the drop is logged and reported in the gateway status — a gap must be visible, never silent.
- **The hard limit, stated plainly:** if the Pi is down for longer than the buffer covers, those minutes are gone. The collar has no store-and-forward either, so nothing recovers them. The daily rollups therefore always carry a coverage percentage (§4.3) so a gap reads as a gap, not as a cow that stopped ruminating.

### 3.4 Gateway health

- Every gateway publishes its heartbeat every 60 s (§3.2). The Pi watches for a missing heartbeat: no heartbeat for 5 minutes → gateway-down alert.
- The heartbeat's "adverts heard in the last minute" number is the early warning for a gateway whose Bluetooth has gone deaf while its Ethernet still works — it would look alive but hear nothing.

## 4. Pi processing

### 4.1 Ingester — pick: a small Python service

**Decision (under Raju's delegation): a small Python service (paho-mqtt + influxdb-client) is the ingester. Node-RED is the runner-up.**

Reasoning: the ingester's work is stateful logic — dedup with sequence-wrap handling, per-cow state, daily rollups, alert thresholds. That is easier to write, test, and log in Python than in Node-RED function nodes. Node-RED stays exactly where it is: the shed's THI and cooling flows. The Python service is one small program with its own tests, and it talks to the same Mosquitto and InfluxDB the shed plan already runs.

**Runner-up: Node-RED.** Already in the shed stack, no new runtime to maintain. Revisit it only if Raju wants a single stack on the Pi; the cost is harder-to-test dedup and rollup logic.

### 4.2 Dedup — the exact rule

- **Dedup key: (collar ID, sequence).** The same minute summary is advertised ~6 times per minute (every 10 s) and heard by 2+ gateways, so one minute can arrive 12+ times. The ingester stores the first copy and drops the rest.
- **Sequence wrap:** the 2-byte sequence wraps at 65,536 (about every 45 days). The ingester only dedups within a rolling window (sequences seen in the last 60 minutes); a sequence number reappearing after the wrap is treated as new, not as a duplicate.
- **Diagnostics kept, not discarded:** for each stored record, keep the number of gateways that heard it and the best RSSI. That is the coverage data the placement plan is judged by (§6, §8).
- **First minute after a boot — DISCARD (v4.5-fw-2, R2).** The first advert after every boot carries placeholder data (temp 25 °C, battery 3600 mV, all-zero behaviour seconds) with the boot sequence — the collar has no real minute yet. The ingester discards the first record for a collar ID when (i) it is the first record ever seen for that collar ID, or (ii) the sequence jumped by more than 60 since the last record for that collar (normal advance is +1/minute; a boot jumps +10080, or +1 for a warm reset). Warm resets (+1) are indistinguishable from a normal minute — one placeholder minute per warm reboot is accepted. **Why the gateway does this instead of the firmware holding the first advert:** holding it would make a collar with a dead accelerometer invisible forever (no minute ever completes), breaking the collar's "beacon, not a brick" promise; the gateway-side rule keeps the collar visible from boot while keeping fake data out of storage. The firmware side of this rule is pinned by a host test (`v4.5/firmware/host/test_app_main.c`, R2 section): the first advert is the placeholder with the boot sequence, and one real minute later the behaviour seconds sum to 60.
- **Timestamp rule (assumption, to confirm against the firmware):** the collar has no wall clock. A record is timestamped at the gateway receipt time, rounded down to the minute. Confirm in the build that the payload's sequence increments on minute boundaries as assumed; if the firmware's minute summary covers the minute just ended rather than the minute in progress, the ingester shifts the timestamp by one minute. Either way the rule is one line and is written down in the ingester, not guessed at later.

### 4.3 Storage — InfluxDB (already in the shed plan)

**Measurement `collar_minute`** — one point per cow per minute (after dedup):

| Tags | Fields |
|---|---|
| `cow_id` (resolved from collar ID via a mapping table entered when collars are fitted; change the mapping in the app when a collar moves to another cow), `barn` | `eat_s`, `rumination_s`, `rest_s`, `walk_s`, `posture_x`, `posture_y`, `posture_z`, `activity_mg`, `battery_v`, `temp_c` (trend-only), `rssi`, `gateways_heard` |

**Measurement `collar_daily`** — one point per cow per day, computed by the ingester at midnight:

| Tags | Fields |
|---|---|
| `cow_id`, `barn` | `rumination_min`, `eat_min`, `rest_min`, `walk_min`, `activity_mean`, `battery_v` (last), `minutes_heard` (of 1,440), `coverage_pct` |

`coverage_pct` is the honesty field: a cow at 100% was heard every minute; a cow at 60% has gaps, and its daily totals are undercounts, not true totals. No daily total is shown without its coverage next to it.

**Measurement `collar_alert`** — one point per alert, with tags `cow_id`, `type` and fields for the value that triggered it.

Retention: per-minute points kept 90 days, daily points kept 3 years (proposal — the exact retention is a build-time setting, not a design constraint).

### 4.4 Alerts

| Alert | Trigger | Notes |
|---|---|---|
| Low rumination | Daily rumination below threshold | Threshold is **set from the herd's own 2-week baseline** after the pilot, confirmed with the vet. A starting proposal (labelled, not a fact): 300 min/day. Do not hard-code a textbook number — a herd's normal is measured, not assumed. |
| Collar offline | No advert for 120 minutes | 120, not 30: cows leave gateway range during milking in the parlour (a separate building), so a short gap is normal. A 2-hour silence while the cow is in the barn is not. |
| Low battery | Battery ≤ 3.20 V warning; ≤ 3.05 V urgent | Taken from the firmware's own thresholds: guard flag trips below 3.30 V, radio switches off below 3.05 V, resumes above 3.10 V. "Urgent" means the collar is about to go silent. |
| Gateway down | No heartbeat for 5 minutes | §3.4. |
| **Heat / calving** | **GATED — DO NOT SHIP** | The heat rule is untested in all simulations and there is no labelled real-cow data. No heat alert may be shown to anyone until labelled data exists and the rule is validated on it. This is a hard gate, not a TODO. |

Alert delivery: the ingester publishes to `koratla/collar/alert`; the shed guide's Telegram flow (bilingual, with cooldowns and a daily digest) picks it up. The Grafana alerts panel shows the same list.

## 5. Dashboard

### 5.1 Grafana (already in the shed plan)

- **Per-cow view:** rumination minutes today with the 7-day average as a line; eating minutes; activity; battery; coverage. One cow per page, selected from a dropdown.
- **Herd overview:** herd mean rumination today; count of cows below the rumination threshold; collars offline; low batteries; mean coverage. One screen, checked at morning milking.
- **Alerts panel:** the live `collar_alert` list, newest first.
- **Coverage panel:** per-gateway adverts heard per minute, and per-cow coverage — the panel that proves the gateway placement works (§6) and the first place to look when numbers look wrong.

### 5.2 Bridge into the dairy app

The shed guide's idea — an MQTT/REST bridge into the farm dashboard app without replacing it — is the right shape. Concretely:

- **What the bridge carries:** once a day (after midnight rollup), the Pi POSTs each cow's daily summary — rumination, eating, rest and walking minutes, battery, coverage — plus any alerts as they happen, to the dairy app's API. The app's "Sensors & collars" tab displays daily summaries and alerts.
- **What stays in Grafana:** all live per-minute data, the per-cow detail views, and the coverage diagnostics. The app is not a second live dashboard; it is where the daily numbers live next to milk, breeding and feed.
- **Build-time item:** the app's API endpoint for this does not exist yet (the app has an API layer, but no collar endpoint). The exact endpoint shape is defined in the build phase, not in this plan.

## 6. Gateway placement

### 6.1 How many, and where

- **BLE range in a steel barn with cows in the way is the unknown.** Plan on ~10 m of usable range (assumption, labelled — it must be measured in the real barn, §8). Gateways are therefore spaced ~6–7 m apart so every spot is within range of at least 2 gateways.
- **Mounting:** high on the barn's centre line, about 3 m up, above cow height and above the feed alleys, so the signal travels over the cows rather than through them. Enclosed (the shed guide's barn air is dusty, humid and ammoniacal), out of reach of cows, with the PoE cable run along the roof structure back to the Pi.
- **Counts:**

| Barn | Length | Gateways | Spacing | Notes |
|---|---|---|---|---|
| A | 25.2 m, 54 places | 4 | ~6.3 m | |
| B | 54.0 m, 125 places | 8 | ~6.8 m | |
| **179-place total** | | **12** | | Matches the firmware's 12-gateway assumption exactly |
| C (50→300 design) | 54.0 m, 125 places | 8 | ~6.8 m | Added in Phase 3 |
| **304-place total** | | **20** | | |

- **Why 12 and not fewer:** the collar loses any minute no gateway hears. Denser placement is the only cover for that, and 12 is the number the firmware's store-and-forward decision was validated against. Fewer gateways would need the firmware decision revisited.
- **Placement is confirmed against the real barn layout, not this table.** The table is the plan; the final positions are marked on the ground in the barn with the range test (§8) before cables are run (§10, decision 3).

### 6.2 Power

**PoE, one cable per gateway.** No mains adapters in the barn, no batteries on gateways. The PoE switch sits with the Pi (outside the barn air, on the shed guide's UPS). If a gateway's cable run exceeds 100 m, that gateway gets a local PoE injector or an intermediate switch — flagged in the build, not assumed away.

## 7. Security

- **MQTT authentication on.** Every gateway has its own username and password on Mosquitto. No anonymous access. The ingester and Grafana use their own credentials.
- **No open ports on the Pi.** Nothing is port-forwarded from the farm router. No collar data is reachable from the internet. The Telegram alerts go out; nothing comes in.
- **No collar data leaves the farm without Raju's say-so.** No cloud upload, no vendor dashboard, no third-party service in this plan. If a cloud backup or a vet portal is wanted later, that is a new decision, not a quiet addition.
- **Gateway updates over the LAN only.** Gateway firmware is updated from the Pi on the farm network, never over the internet, and never automatically.
- **The company ID (§2.1) is a security-adjacent item:** a test ID on a production herd means any BLE scanner can identify the collars as ours. The real ID is part of decision 1.

## 8. Testing / bench plan — what can be tested now vs what needs real collars

**What can be built and bench-tested NOW (no boards, no cows, no Keil):** everything except the collar itself. The gateway code and the Pi code can be tested against a fake collar.

| Test | What it proves | How |
|---|---|---|
| Fake-collar advertiser | Gateway scanning, filtering, parsing | A spare ESP32 (or a phone BLE advertiser app) broadcasts the exact 19-byte advert format from §2.1, with the test company ID and a known payload. The gateway must parse it and publish the exact values sent. |
| Two-gateway dedup | The ingester stores one record per minute | Two gateways hear the same fake collar. InfluxDB must contain exactly one `collar_minute` point per (MAC, sequence). |
| Pi ingester replay | Dedup, storage, rollups, alerts | Replay a recorded log of adverts (including duplicates, out-of-order arrivals, and a sequence wrap) into the ingester and check the stored records and daily totals by hand. |
| Range test (real barn) | The 10 m assumption and the §6 spacing | Walk a fake-collar advertiser through the real barn; record RSSI against distance at gateway mounting height. If usable range is under 10 m, the spacing — and the count — change before cables are run. |
| Offline-buffer test | §3.3 works | Stop the Pi for an hour with the fake collars running; restart; the gateway must replay the buffered minutes and the daily coverage must show no gap. |
| End-to-end dry run | The whole chain before any cow wears a collar | Fake collars + all gateways + Pi + Grafana, running for a week. The dashboard must show the fake cows' rumination exactly as sent. |

**What needs real collars (blocked until boards exist, the Keil build exists, and collars are flashed):** real-barn coverage with cows in the way, real rumination numbers against observed behaviour, real battery life, and the 2-week baseline the rumination threshold is set from.

## 9. Phased rollout

| Phase | What happens | What it proves | What stops the next phase |
|---|---|---|---|
| **0 — Bench (now)** | Gateway + Pi code against fake collars (§8). No cows, no boards. | Scanning, parsing, dedup, storage, dashboard all work. | Dedup fails (duplicates in the database), or stored values don't match what was sent. |
| **1 — Pilot, 2 collars, 2–4 weeks** | 2 collars on 2 real cows in Barn A; 2–3 gateways. Needs boards built, Keil build done, collars flashed — all currently blocked. | Real-barn coverage, real rumination numbers vs observed behaviour, battery in practice, the 2-week baseline. | Coverage below 95% of minutes heard, or rumination numbers that don't match what is seen in the barn. |
| **2 — Barn A, then Barn B** | 4 gateways + 54 collars in A; then 8 gateways + 125 collars in B. | Full-herd data at 179 places. | Pilot stop rules, or the pilot baseline not yet set. |
| **3 — Barn C / 300 cows** | 8 more gateways, collars to 304 places. | The 50→300 design at full scale. | Anything in Phase 2 still failing. |

Each phase gates the next. A phase that fails is fixed and re-run; it is not pushed through on a deadline.

## 10. Open decisions for Raju

1. **Company ID registration.** The collar currently uses the test ID 0xFFFF, which must not ship. Recommendation: register a company ID with the Bluetooth SIG (or use one assigned by the module/firmware vendor if they offer it) before the pilot, so pilot collars don't need re-flashing. What only Raju can supply: the decision to register and the fee (to be confirmed — not quoted here).
2. **Farm Wi-Fi details.** Only needed if the Wi-Fi fallback (§3.1) is ever used, and for the Pi's own connectivity: the farm's network layout, where the Pi sits, and who runs the router. What only Raju can supply: the network details and access.
3. **Gateway count and placement against the real barn layout.** The plan says 12 gateways (4 in A, 8 in B) on the centre line at ~3 m. Recommendation: confirm on the ground with the range test (§8) before cables are run. What only Raju can supply: access to the barn and confirmation of the mounting points.
4. **One Pi or two?** Recommendation: reuse the same Pi 5 as the shed hub — the collar load is tiny (200 records a minute after dedup) next to the cameras and Home Assistant, and it keeps one Mosquitto, one InfluxDB and one Grafana. A second Pi is the fallback only if the hub is ever saturated. What only Raju can supply: the call, if the shed hub's load ever becomes a concern.
5. **Budget.** Recommendation: get quotes for the gateway boards, PoE switch, cabling and enclosures before Phase 1 (no prices are invented in this plan). What only Raju can supply: approval of the quoted amount before anything is ordered — nothing is bought on this plan alone.

## 11. Cost estimate

No prices are invented in this plan. Every line below is "to be quoted" until a real quote exists.

| Item | Qty (179 places) | Price |
|---|---|---|
| ESP32 Ethernet gateway board, PoE-powered (e.g. WT32-ETH01 / Olimex ESP32-PoE) | 12 (2–3 for the pilot) | To be quoted |
| PoE switch (16-port, to cover 12 gateways + spares) | 1 | To be quoted |
| Ethernet cabling + installation (barn runs) | 12 runs | To be quoted |
| Gateway enclosures (dust/humidity/ammonia) | 12 | To be quoted |
| Pi 5 hub | 0 — reused | Already in the shed guide's budget (₹4,59,293 full build). No new Pi in this plan. |
| Second Pi (fallback only, §10 decision 4) | 0 unless needed | To be quoted if needed |
| Company ID registration (§10 decision 1) | 1 | Fee to be confirmed |
| **Barn C addition (304 places)** | +8 gateways, +cabling, +enclosures | To be quoted |

## 12. What this plan does NOT cover

- The collar firmware and PCB (v4.4-fw-3, v4.4 — done, separate).
- The Keil build and flashing (separate; see the firmware's `docs/BUILD.md` and `docs/FLASHING.md`).
- The shed Zigbee sensors, THI control, fans, and cameras (the smart-shed guide).
- The dairy app's herd-management features (milk, breeding, feed, finance, staff).
- The LoRa gateway / ChirpStack work on GhostPi (a separate thread).
- Any cloud service, vet portal, or data sharing outside the farm (see §7 — none is in this plan).

## Decisions needed from Raju

**Decided 2026-12-03 — collar ID:** every collar has a fixed ID (2 bytes, 1–300), set at the factory, stored in flash, broadcast in the advert; the collar-ID → cow mapping lives on the Pi / in the dairy app and is changed there when a collar moves to another cow. The firmware change to add the ID is not yet built.

1. **Company ID** — register a real one before the pilot (recommended) or accept re-flashing pilot collars later.
2. **Farm network details** — Pi location, router access, for the wired backhaul.
3. **Gateway placement** — confirm the 12 mounting points on the ground in the real barns, after the range test.
4. **One Pi or two** — recommended: reuse the shed Pi 5; a second Pi only if the hub saturates.
5. **Budget** — approve the quoted gateway/switch/cabling amount before anything is ordered.
