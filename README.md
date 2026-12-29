# Little-Eyes
Occhietti robot
# Occhietti 👀

Due occhi animati su display, che si svegliano e seguono i movimenti con lo sguardo.

Progetto hobbistico realizzato con l'aiuto dell'AI Claude (Anthropic).

## Cosa fa

- Dorme a occhi chiusi, con le "z" che salgono
- Al primo movimento si sveglia
- Segue con lo sguardo chi si muove a sinistra, al centro o a destra
- Se nessuno si muove, si guarda intorno
- Con tanti movimenti ravvicinati fa gli occhi felici
- Dopo un po' di calma si riaddormenta
- A ogni risveglio cambia il colore dell'iride

## Cosa serve

- 1 scheda CYD Elecrow Wizee-ESP32 (WZ2432R028)
- 3 sensori PIR AM312

## Collegamenti

Ogni AM312 ha VCC su 3V3, GND su GND e OUT sul pin indicato.

| Sensore  | Pin  | Connettore |
|----------|------|------------|
| Sinistra | IO16 | UART1      |
| Centro   | IO25 | GPIO_D     |
| Destra   | IO17 | UART1      |

Sinistra e destra si intendono per chi guarda lo schermo.

## Come caricare lo sketch

1. Nell'IDE di Arduino installare il supporto per le schede ESP32.
2. Da "Gestione librerie" installare **LovyanGFX**.
3. Aprire `occhietti.ino` e selezionare la scheda **ESP32 Dev Module**.
4. Selezionare la porta e caricare.

Dopo l'accensione attendere circa 30 secondi: i sensori hanno bisogno di stabilizzarsi.

## Se qualcosa non va

| Problema | Modifica nello sketch |
|----------|-----------------------|
| Schermo nero | `TFT_BL_PIN` da 27 a 21 |
| Colori in negativo | `TFT_INVERT` a `true` |
| Immagine capovolta | `TFT_ROT` da 1 a 3 |
