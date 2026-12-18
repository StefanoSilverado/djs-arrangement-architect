# DJS Arrangement Architect: manuale utente

Versione 0.2.0 · [English](user-manual.md)

Porti un loop, o le tracce che lo compongono. L'app ne ricava un arrangiamento intero, che puoi ascoltare, cambiare, esportare e rifare nella tua DAW. L'audio resta sul tuo Mac e i tuoi file non vengono mai modificati.

![La prima pagina](img/welcome.png)

## 1. In cinque minuti

1. Trascina i file audio sulla finestra. Il risultato migliore si ha con un file per ogni strumento, tutti della stessa durata e che partono insieme.
2. In **Material** controlla il tempo e che cos'è ogni traccia.
3. Premi **Generate the arrangement**.
4. Premi **Play**. Fai clic su quello che non ti piace e cambialo.
5. **Export** scrive l'audio. **Rebuild** ti spiega come rifare la stessa cosa nella DAW.

## 2. Material: il materiale

![Material](img/material.png)

Ogni riga è una traccia.

| Colonna | Che cosa vuol dire |
|---|---|
| **>** | Ascolta la traccia da sola |
| **What it is** (che cos'è) | Cassa, basso, accordi, voce e così via. L'app usa ognuna in modo diverso, quindi conta: se ha sbagliato, scegli quella giusta |
| **Sure** (sicurezza) | Quanto l'app è sicura. In arancione è un'ipotesi: controlla |
| **Use** (uso) | *Featured* entra più spesso, *Seldom* di rado, *Left out* mai |
| **...** | Rinomina, dividi, ritrova un file perso, togli |

**Tempo.** Se è sbagliato, scrivi quello giusto e premi **Set**. Se il nome del file contiene il tempo ("Kick 122 BPM.wav"), l'app si fida.

**Tonalità e accordi** (Key, Chords) sono un aiuto e possono essere sbagliati, soprattutto tra una tonalità e le sue vicine.

**Un loop solo.** Se hai solo il loop finito, l'app lo divide in tre strati: bassi, colpi e musica. La divisione segue le frequenze e gli attacchi, quindi non può isolare una voce o un pianoforte. Le tracce separate danno sempre di più.

### Registrare dalla DAW

![Il plugin djs-listener](img/listener.png)

Invece di esportare le tracce dalla DAW, puoi registrarle tutte insieme.

1. Metti il plugin **djs-listener** su ogni traccia che vuoi, dopo gli altri effetti. Se vuoi, dagli un nome. Non cambia il suono.
2. Nell'app, in Material, le tracce compaiono da sole.
3. Premi **Import from the DAW**. Ancora non si registra niente.
4. Premi **Play** nella DAW. La registrazione parte da sola, tutte le tracce insieme.
5. Ferma la DAW. Le tracce compaiono nell'app, allineate dallo stesso punto.

Una pausa più corta di circa un secondo non chiude la registrazione. Se la DAW suona in loop, ogni battuta viene registrata una volta sola. Il plugin sente ogni traccia **prima del suo fader**: volume e panorama del mixer non sono compresi.

## 3. Arrange: l'arrangiamento

![Arrange](img/arrange.png)

A sinistra che cosa generare, al centro la timeline, a destra i dettagli di quello che selezioni. I pulsanti *Settings* e *Details* nascondono i due lati.

### Generare

| Regolazione | Che cosa fa |
|---|---|
| **Character** (carattere) | *Safe*: il loop quasi com'è, le tracce entrano ed escono. *Progressive*: cresce, con filtri, fill ed echi. *Creative*: si prende delle libertà |
| **Shape** (forma) | Traccia da club, canzone, versione breve, o uno dei brani aperti come riferimento |
| **Length, Tempo** (durata, tempo) | Se cambi il tempo, l'audio viene adattato |
| **How full** (quanto pieno) | Quante tracce suonano insieme |
| **How much it changes** (quanto cambia) | Quanto una parte è diversa quando torna |
| **Faithful to the material** (fedeltà) | Alta: poche trasformazioni |

In *Advanced* c'è un comando per ogni famiglia di suoni, più le pause e le salite.

**Generate** crea una versione nuova: quella che avevi resta. **Regenerate** rifà questa versione, lasciando stare le sezioni bloccate e le clip che hai cambiato tu.

Le barre a destra ("What the engine checked") confrontano l'arrangiamento con regole scritte. Non sono un giudizio sulla musica: decidono le tue orecchie.

### La timeline

In alto le sezioni e l'energia: la linea blu è quella che si sente, i trattini quella prevista. Subito sotto ci sono le **battute** (Bars) e il **tempo** in minuti e secondi (Time). Poi una riga per traccia. *Transitions* e *Impacts* contengono riser, rullate, swell e impatti. Sono sempre **rumore bianco filtrato**, mai un pezzo del tuo materiale, così stanno bene con qualsiasi traccia. Anche i fill a fine sezione sono rullate di rumore. I tuoi suoni marcati FX restano usati come accenti all'inizio di una sezione.

| Per fare questo | Fai così |
|---|---|
| Ingrandire | Rotella del mouse. **Z** mostra tutto |
| Scorrere | Trascina in un punto vuoto. Maiuscole e rotella scorre le tracce |
| Spostare il punto di ascolto | Clic sull'energia o sulle battute |
| Scegliere un loop | Trascina lungo le battute. **L** lo accende e lo spegne |
| Spostare una clip | Trascinala. Con Alt la copi, con Cmd ignori la griglia |
| Allungarla o accorciarla | Trascina un bordo |
| Dissolvenza | Trascina un angolo in alto |
| Dividere al punto di ascolto | **S** |
| Selezionarne più di una | Maiuscole e clic, o Cmd A per tutte |
| Una clip nuova | Doppio clic in un punto vuoto |
| Tutto il resto | Tasto destro |

**M** e **S** accanto a ogni nome tolgono una traccia o la fanno suonare da sola; il cursore è il volume, e un doppio clic lo riporta a zero.

### Una clip

![Una clip](img/clip.png)

Volume, dissolvenze, trasformazioni e i passi per rifarla nella DAW. *Variant* mette al suo posto un altro trattamento dello stesso suono. Spegni una trasformazione con il suo interruttore, o aggiungine una: cambio di durata, intonazione, rovescio, riordino, stutter, ripetizione, ricampionamento, passa-basso, passa-alto, gate, delay, riverbero, transienti, volume, silenzio a tempo, rumore bianco.

### Una sezione

![Una sezione](img/section.png)

Clic sul suo nome sopra la timeline. *Generate again* rifà solo quella. **Lock** la tiene com'è, qualunque cosa rigeneri. *Duplicate* e *Remove* spostano quello che viene dopo.

## 4. Reference: il riferimento

![Reference](img/reference.png)

Scegli uno o più brani di cui ti piace la struttura. L'app legge dove cominciano le sezioni, quanto durano e come si muove l'energia. Correggi i nomi sbagliati, premi **Use this structure**, poi **Generate**. Viene seguita solo la struttura: nessun suono di quel brano finisce nel tuo.

**Provare un brano dopo l'altro.** I brani che apri restano nel progetto. In *Arrange* li trovi tutti nell'elenco **Shape**: scegline uno e premi **Generate**. La durata segue quella del brano. Ogni prova diventa una versione, con il nome del brano nell'elenco delle versioni. (*Regenerate* tiene le sezioni che ci sono: per seguire un altro brano usa *Generate*.)

In questa pagina **Song** passa da uno all'altro, **Add songs** ne apre altri e **Remove** toglie quello che vedi.

## 5. Versions: le versioni

![Versions](img/versions.png)

Ogni *Generate* aggiunge una versione. Selezionane una e premi **Compare**: diventa B, e quella aperta è A. I pulsanti A e B accanto al volume passano dall'una all'altra mentre la musica suona, nello stesso punto. Lo fanno anche i tasti A e B.

## 6. Rebuild: rifarlo nella DAW

![Rebuild](img/rebuild.png)

Come rifare l'arrangiamento nella DAW, passo per passo, per traccia o per sezione. Ogni passo viene da una clip che esiste davvero.

- **Verde, exact:** copia, sposta, taglia. Suona uguale.
- **Blu, rebuild:** un effetto della tua DAW con i valori indicati. Simile, non identico.
- **Arancione, by hand:** difficile da rifare; usa l'audio esportato da qui.

*Show it in the timeline* apre la clip, *Hear it* la fa sentire, *Save as PDF* ti dà un elenco da tenere accanto.

## 7. Export: esportare

![Export](img/export.png)

Scegli che cosa vuoi e una cartella. Le tracce partono tutte da battuta 1: nella DAW le metti all'inizio e sono già allineate. Sommate danno il mix intero. Non c'è mastering: il punto più forte resta sotto 0 dB.

## 8. I progetti

**Save** scrive un file `.djsarch`, che punta ai tuoi file audio. *File > Copy the audio beside the project* mette tutto in un posto solo, per spostarlo o conservarlo. *Check the project* cerca i file persi.

Ogni pochi secondi il lavoro non salvato viene messo da parte: se l'app si chiude per errore, la prima pagina ti propone di recuperarlo.

## 9. I tasti

| Tasto | Che cosa fa |
|---|---|
| Spazio | Suona, pausa |
| Invio | Torna all'inizio |
| Sinistra, destra | Quattro battute indietro, avanti |
| S, M, Canc | Divide, silenzia, cancella la clip selezionata |
| Cmd D, Cmd A | Duplica, seleziona tutto |
| L, Z | Loop, mostra tutto |
| A, B | Ascolta una versione o l'altra |
| da 1 a 6 | Le pagine |
| Cmd Z, Maiusc Cmd Z | Annulla, ripeti |
| Cmd S, Maiusc Cmd S | Salva, salva con nome |
| Cmd O, Cmd N, Cmd I, Cmd E | Apri, nuovo, aggiungi audio, esporta |

## 10. Se qualcosa non va

| Che cosa succede | Che cosa fare |
|---|---|
| L'arrangiamento è fuori tempo | Il tempo è sbagliato: correggilo in Material e genera di nuovo. Controlla che i file partano insieme |
| Un suono è usato in modo strano | Guarda *What it is* in Material |
| Le tracce della DAW non compaiono | Il plugin è sulla traccia, e la traccia non è congelata? App e DAW devono essere sullo stesso Mac |
| Resta su *Armed* | Premi Play nella DAW: la registrazione parte da lì |
| Una traccia dice *Missing* | Il file è stato spostato: clic su **?** e indica dov'è |
| Non si sente niente | **Audio**, in alto a destra: scegli l'uscita e premi *Test tone* |
