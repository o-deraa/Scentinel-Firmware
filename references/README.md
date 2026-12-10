# references

Local copies of the project's own source material. PDFs are not committed (see
`.gitignore`); this file records what they are and how they may be used.

| Source | File (kept locally, untracked) | Use |
|---|---|---|
| ETS IoT A proposal deck, D. N. G. W. Adhimukti (5027251063), 29 Oct 2026 | `Scentinel - ETS IoT A - 5027251063.pdf` | Research framing, class list, system block diagram |

| Datasheet | Stored | Use |
|---|---|---|
| Hanwei MQ-2 / MQ-5 / MQ-7 / MQ-8 | not stored | Heater voltage, cycle, resistance, preheat |
| TI ADS1115 (SBAS444E) | not stored | Only if the fitted ADC is identified as ADS1115 |
| Espressif ESP32-C3 ADC / GPIO docs | not stored | ADC1/ADC2 channel limits |

## Prior-work journal: excluded

The IJEIS paper supplied earlier (`105828-417082-1-PB.pdf`) is **not** part of
this project's baseline. It was not used as a source for any sensor mapping,
class list, preprocessing step or expected accuracy, and it must not be cited as
justification in reports.

Consequences, so nobody re-imports it by accident:

- The five reference classes (normal, dupa, rokok, kayu, kain) come from
  `PROJECT.md`, not from the paper.
- Sensor set (MQ-2/5/7/8), external ADC and DHT11 come from the physical board.
- `MinMaxScaler` + `SVC(kernel='rbf')` is a design choice to be justified and
  tuned on Scentinel's own data in P6. SVM as the classifier is required by
  `PROJECT.md`; the remaining hyperparameters are open.
- No accuracy figure is inherited. Scentinel reports only metrics measured on
  its own held-out sessions.

The PDF may still sit on disk; it is ignored, unused and not opened.
