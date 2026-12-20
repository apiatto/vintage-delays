# S-550 Editor (in corso)

Editor per Logic del campionatore Roland S-550, sul modello di `plugins/proteus`.
Specifica, piano e mockup nella cartella del progetto `s550/`.

- `Source/S550Sysex.h`: indirizzi, codifica a nibble, checksum Roland, messaggi RQ1/DT1/handshake, tabelle di patch e tone.
- `tests/sysex_test.cpp`: test senza hardware (`ctest -R s550_sysex`).
- `tools/read_s550.py`: fase 1, **solo letture** (manda soltanto RQ1 alle aree parametri; mai DT1, mai wave data).
  `python3 tools/read_s550.py "S-550" "S-550"` (nomi delle porte da `tools/list_ports.py`);
  `... listen 60` ascolta soltanto, per vedere cosa manda l'unità quando si edita un tone dal pannello.
- `tools/decode_s550.py`: legge i .syx catturati e stampa nomi e parametri principali.

Tutto nell'S-550 è RAM: un DT1 cambia la memoria di lavoro, non il floppy.
