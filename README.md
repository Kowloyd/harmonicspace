# HARMONIC SPACE 1.0

> **Stanje:** testirano na Linuxu. Windows verzija se gradi na GitHub-u (Actions > Windows > Run workflow). AU i Mac još nisu isprobani.

MIDI određuje harmonike, a ulazni zvuk ih pobuđuje. Ova verzija sadrži sva tri motora: **Harmonic Resonator**, **Sympathetic Reverb** i **Spectral Cloud**, uz ADSR, modulaciju, rutiranje, harmoniju, ritam i master efekte.

## Pravljenje na Macu

Potrebni su Xcode (App Store, jednom ga otvorite) i CMake 3.22 ili noviji. U Terminalu:

```
cd putanja/do/HARMONIC_SPACE
bash build_mac.sh
```

Skripta preuzima JUCE 8.0.10, pravi AU, VST3 i samostalnu aplikaciju, pokreće testove i Apple `auval`, i instalira pluginove u:

- `~/Library/Audio/Plug-Ins/Components` (AU)
- `~/Library/Audio/Plug-Ins/VST3` (VST3)

Samostalna aplikacija ostaje u `build/HarmonicSpace_artefacts/Release/Standalone`.

## Logic Pro (AU)

1. Napravite traku sa zvukom koji želite da obradite.
2. Napravite softversku instrumentalnu traku. U polju za instrument izaberite **AU MIDI-controlled Effects > Harmonic Space**.
3. U prozoru plugina, gore desno, pod **Side Chain** izaberite traku iz prvog koraka.
4. Svirajte note na instrumentalnoj traci. Da ne čujete original dvaput, utišajte izlaz prve trake (Output: No Output) ili stavite Dry/Wet na 100 %.

## Drugi DAW-ovi (VST3)

Stavite plugin kao efekat na audio traku, pa MIDI sa druge trake usmjerite na njega. Podešavanje zavisi od DAW-a.

Za probu bez MIDI-ja koristite klavijaturu u dnu prozora dok zvuk svira.

## Sympathetic Reverb

Uključite ga dugmetom **REVERB**, a podesite na stranici **SPACE**.

- **SPACE:** Room, Chamber, Hall, Cathedral i Infinite (rep koji se ne gasi, zaustavlja ga CLEAR). Decay je vrijeme pada za 60 dB.
- **SYMPATHETIC NETWORK:** do 128 „žica“ naštimovanih na note koje svirate. **Sympathy** na 0 % je običan reverb, a na 100 % u prostor ulazi samo ono što žice pokupe, pa bez note nema zvuka.
  - **Modes:** broj žica po noti. **Overlap** ih blago raštimava, pa dobijate treperenje.
  - **Link** povezuje žice, pa pobuđuju jedna drugu i duže zvone. **Feedback** vraća zvuk prostora u žice.

## Spectral Cloud

Uključite ga dugmetom **CLOUD** u vrhu, a podesite na stranici **CLOUD**. Radi i bez MIDI-ja.

- **SPECTRUM**
  - **FREEZE** zamrzava trenutni zvuk. *Freeze morph* bira između živog i zamrznutog, a *Freeze feed* polako dodaje novi zvuk u zamrznuti.
  - **Blur** usporava svaku promjenu, **Hold** produžava svaku frekvenciju, **Smear** je razliva na susjedne.
  - **Shift** pomjera sve frekvencije za isti broj Hz (zvuk postaje neharmoničan), a **Pitch** transponuje u polutonovima.
  - **Focus** propušta samo harmonike nota koje svirate. Kad pustite note, ostaje posljednji akord.
  - **Drift**, **Disperse** i **Rotate** pokreću zvuk: lagano lutanje, kašnjenje po frekvencijama i vrh koji putuje kroz spektar.
- **GRAINS** sjecka posljednje 3 sekunde zvuka na zrna. **Mix** na 0 % ih isključuje. Rezultat zatim prolazi kroz SPECTRUM.
- **TEXTURE** daje karakter: Metallic, Glass, Air, Choir, Bell, Shimmer ili Abstract.

Cloud kasni oko 55 ms zbog spektralne obrade. Suvi zvuk ne kasni.

## Rutiranje

Na stranici **ROUTING**:

- **Serial:** Resonator > Reverb > Cloud. Isključeni motori se preskaču.
- **Parallel:** svaki motor sluša ulaz.
- **Hybrid:** sami određujete koliko koji motor šalje sljedećem (SENDS).

LEVELS određuje koliko se svaki motor čuje u wet signalu. Dijagram pokazuje stvarne nivoe veza.

U režimu Serial sa uključenim rezonatorom zvuk kreće tek kad svirate notu.

CLEAR prazni sve repove, a KILL utišava wet signal. FREEZE u vrhu prozora zamrzava sva tri motora, a onaj na stranici CLOUD samo Cloud.

## Harmonija (HARMONY)

- **MORPH** prelazi između tri rasporeda harmonika: A prirodni, B prošireni, C neharmonični. *Time* određuje brzinu prelaza.
- **BLOOM:** izabrani harmonici rastu poslije udara umjesto da samo opadaju. *From* i *To* biraju koji.
- **GLIDE** klizi visinu rezonatora između nota. Reverb i Cloud ne klize.
- **CHORD** prepoznaje akord (naziv se vidi u uglu), uključuje raspored glasova i *Root bass*, koji dodaje osnovni ton ispod akorda. **MEMORY** drži posljednji akord.
- **SCALE** veže dodate intervale za skalu, a **SNAP KEYS** i odsvirane note. Prirodni harmonici se nikad ne pomjeraju.
- **Intervali** dodaju rezonancije uz svaku notu. Izmjene važe od sljedeće note.

## Ritam (RHYTHM)

- **STEPS:** 16 koraka sa osam traka. Crtajte mišem. *Mod A* i *Mod B* su izvori *Step A* i *Step B* u matrici i rade i kad je gate isključen.
- **GATE** se uključuje sa ON. Režimi: *Volume* siječe jačinu, *Harmonic* naizmjenično otvara grupe harmonika, *Resonance* siječe ulaz u motore pa repovi zvone, *Hybrid* kombinuje.
- *Trigger* pokreće korake po taktu, po zvuku na ulazu ili po MIDI notama. *Euclid hits* iznad 0 zamjenjuje traku Gate.
- Resonator, Reverb i Cloud imaju svoju dubinu i svoju brzinu, za poliritmove.
- **ARPEGGIATOR** svira note rezonatorima. Zvuk i dalje daje samo ulaz.

## Master efekti (FX)

Filteri i EQ, saturacija (Tape, Tube, Soft Clip, Exciter), chorus (četiri vrste), delay (tri vrste), ducking i širina. Djeluju na wet signal.

## Preseti, Random i MIDI Learn

- **PRESETS:** pretraga, kategorije, omiljeni (zvjezdica), čuvanje, preimenovanje, uvoz i izvoz. Vaši preseti su na Macu u `~/Library/Audio/Presets/Harmonic Space`.
- **RANDOM** mijenja izabranu grupu kontrola, sa podesivom jačinom. Ne dira nivoe ni uključivanje motora.
- **Desni klik na kontrolu:** MIDI Learn, zaštita od Random-a i vraćanje na početnu vrijednost. Narandžast naziv čeka kontroler, a svijetloplav je zaštićen.
- **MACROS 1-4** su izvori u matrici: povežite ih sa bilo čim na stranici MOD.
- **MPE** se uključuje na stranici HARMONY.

## ADSR i modulacija

Otvorite stranicu **MOD**.

- **ADSR** oblikuje jačinu svake note. **Amount** određuje koliko: na 0 % zvuk prirodno zvoni, na 100 % ga potpuno vodi ADSR. Kad je Amount visok, Env Release može prekinuti rep prije nego što rezonator utihne.
- **LFO 1-4:** izaberite oblik i brzinu u Hz (`Free`) ili podjelu takta (`1/4`, `1/8T` ...), koja prati tempo projekta. **NOTE** pokreće LFO iz početka sa svakom notom.
- **ENV 2 i ENV 3** (dugme u uglu) su dodatne anvelope za matricu, zajedničke za sve note.
- **Modulation Matrix** ima 16 redova (dugme 1-8 / 9-16) i krivu za svaki. U svakom redu izaberite izvor, šta se mijenja i koliko (od -100 do 100 %). Ista kontrola može imati više izvora. Odredišta su i kontrole reverba (Space Size, Sympathy, Feedback ...). Dvoklik vraća Amount na 0.

Za početak: `LFO 1` > `Level` > 80 % daje pulsiranje, a `LFO 1` > `Pitch` > 10 % blagi vibrato (kriva je kvadratna, pa male vrijednosti daju fine pomake).

Modulacija je zajednička za sve note. Izvori Envelope, Velocity, Note i Aftertouch prate posljednju notu.

## Windows i Linux

Gotov Windows paket: na GitHub-u otvorite Actions > Windows, izaberite posljednju uspješnu gradnju i preuzmite `Harmonic_Space_Windows`. Uputstvo je u paketu.

Za gradnju kod sebe (na Windowsu je potreban Visual Studio 2022 sa C++):

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

Na Linuxu su potrebni razvojni paketi navedeni u `docs/Linux Dependencies.md` u JUCE-u.
