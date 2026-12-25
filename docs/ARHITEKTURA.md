# Arhitektura (verzija 1.0, u razvoju)

## Moduli

```
GUI  ->  Plugin (JUCE)  ->  Engines (čist C++20, bez JUCE-a)
              |
          Parameters (APVTS, preseti)
```

Zavisnosti idu samo udesno. Motori ne znaju za JUCE, GUI ni format plugina, pa se testiraju samostalno.

## Tok signala

`ulaz -> Input -> [Resonator, Reverb i Cloud preko Routing-a, sa ritmičkim gate-om] -> Master efekti -> Wet -> limiter -> Dry/Wet -> Output`

Motore i rutiranje povezuje `Source/Core/HarmonicSpaceCore.h`.

Limiter djeluje samo na wet signal. Funkcija `connect()` računa pojačanja svih veza, a dijagram u prozoru crta iste vrijednosti.

## Harmonic Resonator

Svaki parcijal je kompleksni jednopolni rezonator, posebno za lijevi i desni kanal:

`z[t] = r·e^(jω)·z[t-1] + g·x[t]`, izlaz je `Re(z)`.

- Promjena frekvencije ili trajanja ne mijenja trenutnu veličinu `z`, pa pitch bend i kretanje nemaju skokove.
- Panorama djeluje na ulazu rezonatora, iz istog razloga. Nivo parcijala djeluje na izlazu, sa postepenim prelazom, pa se modulacija čuje odmah i kad je Decay dug.
- `r` se računa iz T60, pa je trajanje isto na svakoj frekvenciji uzorkovanja.
- Koeficijenti se osvježavaju na 64 uzorka, po satu nezavisnom od veličine bafera.
- Parcijali iznad 20 kHz (ili 0,45 fs) se ne računaju. Sistem je linearan, pa mu oversampling ne treba. Trebaće nelinearnim efektima.

**Glasovi:** 32 držane note, do 32 repa i 8 mjesta za kratko gašenje (30 ms). Kad repova ima previše, prvo se gasi najtiši. Kad je pritisnuto više od 32 note, gasi se najstarija. Otpuštena nota više ne sluša ulaz, ali zvoni po parametru Release.

## Sympathetic Reverb

- **Mreža:** do 128 kompleksnih rezonatora, raspoređenih po odsviranim notama. Kad ih ponestane, prvo se koriste najtiši otpušteni, pa najviši harmonici držanih nota.
- **Prostor:** rane refleksije (10 po kanalu), 4 allpass difuzora po kanalu i FDN sa 16 linija i Hadamardovom matricom. Pojačanje svake linije računa se iz Decay-a, a filter iz trajanja visokih frekvencija na 5 kHz, pa je rezultat isti na svakoj frekvenciji uzorkovanja.
- **Povratna veza** kasni tačno 64 uzorka, pa zvuk ne zavisi od veličine bafera. Signal se za svaki mod vraća u fazi i dijeli pojačanjem mreže na toj frekvenciji.
- **Zaštita od mikrofonije:** povratni signal nikad nije jači od -18 dB u odnosu na posljednji nivo ulaza, a ta granica i sama opada. Zato se rep uvijek gasi, osim u režimima Infinite i Freeze, gdje se namjerno zadržava. `tanh` dodatno ograničava petlju.
- Kad je reverb isključen, ne računa se. Linije se prije toga isprazne, da se stari rep ne vrati.

## Spectral Cloud

- **Spektar:** STFT sa prozorom od oko 43 ms (2048 uzoraka na 48 kHz, 8192 na 192 kHz) i preklapanjem od 75 %. Oba kanala idu kroz jedan FFT. Za svaki bin se mjeri tačna frekvencija, a zvuk se ponovo gradi sa neprekidnim fazama, pa zamrznut zvuk nema petlju.
- **Opterećenje:** jedan okvir je podijeljen u osam koraka na osam uzastopnih blokova od 64 uzorka, da mali baferi nemaju skokove.
- **Zrna:** do 64 istovremeno, iz snimka posljednje 4 sekunde. Zrno se ne pokreće ako bi brzom reprodukcijom prestiglo snimak. Povratna veza je normalizovana prema broju preklopljenih zrna i ograničena sa `tanh`.
- **Nivo:** podešen za tonski zvuk (+1,4 dB). Čist šum izlazi oko 3 dB tiši.

## ADSR i modulacija

ADSR je poseban za svaki glas i množi njegov izlaz: `1 - Amount + Amount × env`. `Source/Modulation/ModMatrix.h` sadrži 4 LFO-a i 8 veza. Računa se na 64 uzorka, na istom satu kao rezonator, i dodaje na vrijednosti kontrola. Sinhronizovani LFO prati poziciju pjesme dok DAW svira. Skokovi (Square, S&H) su izglađeni na 3 ms.

Redosljed u listama izvora, odredišta i oblika čuva se u projektima, pa se nove stavke dodaju samo na kraj.

## Put MIDI nota (`Source/Harmony/NotePath.h`)

`tipke -> pedala i memorija akorda -> arpeđator -> skala, raspored i intervali -> motori`

Za svaku pokrenutu notu pamti se šta je proizvela, pa otpuštanje gasi tačno te note i kad se podešavanja u međuvremenu promijene. Ako dvije tipke daju istu notu, gasi se tek sa posljednjom.

## Ritam (`Source/Rhythm/RhythmGate.h`)

Jedan obrazac čitaju četiri „svirača“ (rezonator, reverb, cloud, cijeli wet), svaki svojom brzinom. Stanje se računa na 64 uzorka (1,3 ms na 48 kHz) i između se ravnomjerno mijenja. Arpeđator i trigeri imaju istu preciznost.

## Master efekti (`Source/Effects/MasterFx.h`)

Saturacija koristi ADAA (razliku integrala krive) umjesto oversamplinga: slično potiskivanje aliasinga uz manje procesora. Isključen efekat propušta signal bez ijedne promjene.

## Kontrole novih modula

Nalaze se u jednoj tabeli, `Source/Plugin/ParameterTable.h`. Iz nje nastaju i parametri i brzi pristup sa audio niti.

## Audio nit

Bez alokacija, zaključavanja i rada sa fajlovima. Parametri se čitaju iz atomičnih vrijednosti, a prikaz dobija podatke kroz atomične nizove. MIDI se primjenjuje na tačnom uzorku.

## Plan

| Verzija | Sadržaj | Stanje |
|---|---|---|
| 0.1 | Okvir, Harmonic Resonator, 5 preseta + Init | urađeno |
| 0.2 | ADSR, 4 LFO-a, matrica modulacije, 3 nova preseta | urađeno |
| 0.3 | Sympathetic Reverb, rutiranje za dva motora, 5 novih preseta | urađeno |
| 0.4 | Spectral Cloud, rutiranje za tri motora, 5 novih preseta | urađeno |
| 1.0 | Morph, akordi, skale, intervali, Bloom, glide, MPE, arpeđator, sekvencer i gate, makroi, Random, MIDI Learn, master efekti, korisnički preseti, 11 novih preseta | napisano, **nije kompajlirano** |

## Odstupanja od specifikacije

- 30 fabričkih preseta umjesto 100, po dogovoru za ličnu upotrebu.
- Harmonijski sekvencer i ritmički gate su jedan sekvencer. Parametre harmonika vode trake Mod A i Mod B preko matrice.
- Oversampling 1x/2x/4x zamijenjen je sa ADAA u saturaciji. Ostatak sistema je linearan.
- LFO nema crtani (Custom) talas, fazu ni fade. Morphing između modulacija nije napravljen.
- Povratna sprega postoji unutar motora, ali ne i kao posebna veza između njih u matrici rutiranja.
- Pojedinačno podešavanje svakog od 64 parcijala nije napravljeno.
