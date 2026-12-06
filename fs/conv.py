import re

with open("bap_tracks.h", "r", encoding="utf-8") as f:
    text = f.read()

def parse_array(name):
    match = re.search(rf"\b{name}\b[^\{{]*\{{([^}}]+)\}}", text)
    if not match:
        return []
    return [int(x.strip()) for x in match.group(1).split(",") if x.strip()]

# Wczytaj dostępne pary (d_k, m_k)
tracks = []
for idx in (1, 2, 3):
    d = parse_array(f"d{idx}")
    m = parse_array(f"m{idx}")
    if d and m:
        # Zamień (d, m) na listę przedziałów: (start_ms, end_ms, freq_hz)
        intervals = []
        n = min(len(d) - 1, len(m))
        for i in range(n):
            t0, t1 = d[i], d[i + 1]
            if t1 > t0:
                intervals.append((t0, t1, m[i]))
        tracks.append(intervals)

if not tracks:
    raise ValueError("Nie znaleziono żadnych kompletnych par dN / mN w tracks.h")

# Zbierz wszystkie punkty graniczne czasu
points = sorted({t for tr in tracks for (t0, t1, _) in tr for t in (t0, t1)})

def active_freq_at(track_intervals, t):
    # Zwraca częstotliwość aktywną w chwili t (lub 0)
    for t0, t1, freq in track_intervals:
        if t0 <= t < t1:
            return freq
    return 0

# Zbuduj monofoniczny strumień (priorytet: track 0 -> track 1 -> track 2...)
raw_events = []
for i in range(len(points) - 1):
    t0, t1 = points[i], points[i + 1]
    dur = t1 - t0
    if dur <= 0:
        continue

    freqs = [active_freq_at(tr, t0) for tr in tracks]
    # Wybierz pierwszą niezerową częstotliwość zgodnie z priorytetem ścieżek
    chosen = next((fr for fr in freqs if fr > 0), 0)

    # Scal z poprzednim wpisem, jeśli częstotliwość jest taka sama
    if raw_events and raw_events[-1][0] == chosen:
        prev_freq, prev_dur = raw_events[-1]
        raw_events[-1] = (prev_freq, prev_dur + dur)
    else:
        raw_events.append((chosen, dur))

lines = [
    "# SHITBOX Audio Format (AFF)",
    "# frequency_hz,duration_ms",
    "# Merged monophonic tracks",
]
for freq, dur in raw_events:
    lines.append(f"{freq},{dur}")

with open("merged.aff", "w", encoding="utf-8") as f:
    f.write("\n".join(lines) + "\n")

print(f"Zapisano merged.aff ({len(raw_events)} wpisów).")