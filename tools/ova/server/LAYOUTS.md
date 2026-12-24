# Eigene OVA-Anzeigen

Die Vorlagen sind für Vamp, Classic und Race standardmässig aktiv.
Mit `set g_ovaLayouts 0` verwendest du die eingebauten Ansichten. Die
Standardvorlagen behalten die 3D-Podien und die zweispaltige Punktetafel.
Kopiere für eine Änderung nur die gewünschte Datei aus `openvamparena/layouts`
in denselben relativen Pfad unter deinem Serverprofil. Lade die Karte nach
Matchende mit `map <Kartenname>` neu. Bei Änderung der Moduldateien zuerst
`exec modules/server.cfg` und die eigenen Overrides ausführen. Bei einem
ungültigen Layout meldet das Serverlog den Dateinamen.

## Beispiel

```text
# message.layout
v1 message any 0 warmup tc 0 88 244 50 112e f875
350 2800 160 260 -6 2 1 1 0 server
names.plain
box 0 0 4 50 f54f
title 15 10 215 13 fc9f left display WILLKOMMEN
self 15 28 214 12 ffff left mono
```

Die erste Zeile enthält Version, Ereignis, Modus (any, vamp, classic, race),
Zielgruppe, Zustand (any, warmup, play, end), Anker, X, Y, Breite, Höhe,
Hintergrund und Rahmen. Zielgruppen sind 0 alle, 1 aktive Spieler, 2 Zuschauer,
3 Rot, 4 Blau und 5 plus Clientnummer für einen Slot. Diese Auswahl steuert
Sichtbarkeit. Alle Definitionen sind öffentlich. Keine privaten Inhalte eintragen.

Der Anker besteht aus t/c/b für oben, Mitte, unten und l/c/r für links,
Mitte, rechts. tl setzt absolute Koordinaten. Alle anderen Anker beziehen
sich auf den jeweiligen Rand oder Mittelpunkt. Das Spielfeld für Anzeigen
umfasst 640 × 480 Einheiten und wird proportional eingepasst. Farben haben vier
Hexziffern in Kleinbuchstaben für Rot, Grün, Blau, Deckkraft. 0000 ist transparent.

Die zweite Zeile legt Verzögerung, Dauer, Einblendzeit, Ausblendzeit in ms,
vertikale Verschiebung, Priorität, Überspringen (0/1), Zeilenzahl, Zeilenabstand
und Sortierung fest. Dauer 0 folgt dem Ereignis. Fenster verlängern keine
Spielphase. Die höchste aktive Priorität pro Ereignis gewinnt, bei Gleichstand
die erste Datei in der Liste unten. Bearbeite den Ereignisnamen in einer
zweiten Datei, um bei demselben Auslöser einen späteren Abschnitt zu zeigen.
Der lokale Befehl `ova_skip` überspringt die aktuelle Vorlage. Die normalen
Spielanzeigen und Tasten bleiben verfügbar.

## Dateien und Daten

Dateinamen entsprechen den folgenden Ereignissen mit der Endung .layout.

- round und match zeigen die eingefrorenen MVP-Daten name, kills, damage,
  bei round zusätzlich team und bei match mvps.
- summary zeigt nach Rundenende name, damage und percent im verfügbaren
  Pausenfenster. rank unterstützt place, name, elo, delta und change.
- board und final nutzen die angeforderte bzw. abschliessende Punktetafel.
  Felder sind team, name, score, kills, deaths, damage, ping, mvps, place und
  percent. Sortierung server erhält die Reihenfolge, score, damage und kills
  sortieren absteigend, ping aufsteigend.
- accuracy folgt der lokalen Taste und bietet weapon, current, last und overall.
- race und records zeigen Spieler und Bestzeit mit racer und best, die
  Streckenrangliste mit place, name und time.
- balance nutzt notice für die Teaminfo. message wird beim Einstieg im Warmup
  angezeigt. potm und series ersetzen den Titel während des aktiven Live-Clips
  im passenden OVA-Client. Die Vorschau vor dem Clip und die Exportbedienung
  bleiben lokal.

Pro Element folgen auf den Feldnamen X, Y, Breite, Höhe relativ zum Fenster
und Farbe. Für Texte folgen left, center oder right und mono, display oder
shadow. Höhe bestimmt die Schriftgrösse. title erhält zum Schluss ein einzelnes
ASCII-Wort mit Unterstrichen als Leerzeichen. self, red, blue und roundno
sind einzelne Werte. box zeichnet eine Fläche. icon erhält eine numerische
Waffen-ID für ein bereits geladenes Symbol. Die Dateireihenfolge bestimmt
die Zeichenreihenfolge. Setze Abstände über die Koordinaten. Entferne eine
Spalte durch Löschen ihrer Zeile und passe die Titel entsprechend an.
Zahlenformate sind feldgebunden. Zeiten erscheinen als MM:SS.mmm,
Änderungen mit Vorzeichen und Prozentwerte mit Prozentzeichen.

## Ablauf, Namen und Vorlagen

Bearbeite `modules/presentation.cfg` für das Zeitfenster der Spielphase.
Entferne die beiden Schrägstriche vor der gewünschten Einstellung.
`g_ovaMvpDelayMs` gibt der Rundenübersicht standardmässig 2000 ms Zeit,
danach erscheint der Runden-MVP für `g_ovaRoundMvpMs` (2500 ms).
Für eine kürzere Pause etwa `set g_ovaMvpDelayMs 1500` setzen und in
`summary.layout` den zweiten Wert der Zeitzeile ebenfalls auf 1500 ändern.
Die Übersicht fasst bis zu 16 Spieler und kürzt leere Zeilen.
Nach der letzten Runde gelten Intro, Match-MVP, Ranking und Schlussstand
gemäss Modulwerten und vorhandenen Daten. Die Clip-Auswahl bleibt beim
Replay-System. Die Zeitzeile einer Vorlage kann das verfügbare Fenster
verkürzen. Sie ändert weder die Matchregeln noch die Reihenfolge der
Spielphasen. Bei manueller Punktetafel und Accuracy bleibt ein Rückfall aktiv.

Nach der Zeitzeile wählt `names.plain` den Klartext. Nur board und final
verwenden ab Werk `names.effects`. Für eine weitere v1-Ansicht diese Zeile
ausdrücklich ändern. Effekte setzen eine vorhandene, eindeutig zuordenbare
Namensvorlage voraus. Historische Einträge ohne diese Daten bleiben schlicht.

`original` wählt die eingebaute Darstellung mit ihrer eigenen Geometrie
und Animation. Bei board und final bestimmen Fenster und zwei zusätzliche
Farben die Platzierung und die Balken für Blau und Rot. Um ein eigenes
Fenster zu gestalten, ersetze die ganze original-Zeile durch die gewünschten
Elementzeilen. Mehrere Vorlagen enthalten auskommentierte Beispiele.
Angaben zu Elementen, Zeilenabstand und Textstilen gelten für diese Blöcke.
Speichere mit ASCII-Zeichen, ohne BOM. Varianten zuerst auf einer Testkarte
prüfen. Eigene Dateien im Instanzprofil vor einem Update aufbewahren.

## HUD, Chat und Arena

Die drei folgenden Dateien haben feste, kompakte Formate und bleiben an
ihren Dateinamen gebunden. Persönliche Positionen und der HUD-Editor haben
Vorrang. Die Werte ändern keine lokale Konfigurationsdatei.

- `live.layout` beginnt mit `live1` sowie Rot, Blau und neutraler Schriftfarbe.
  Es folgen optional scores, timer, alive, red, blue, race oder accuracy,
  jeweils einmal mit X-Versatz, Y-Versatz und Grösse in Prozent (75–120).
  X erlaubt −60 bis 60 und Y 0 bis 50. Bei accuracy gilt X −60 bis 0 und
  Y −50 bis 50. Für die Schriftfarben ist mindestens Deckkraft b nötig.
- `chat.layout` enthält `chat1`, Hintergrund, Rand, Verlaufshintergrund,
  Grösse in Prozent (75–120), Y-Versatz (−20 bis 20) und X-Versatz (0–70).
  Die Fortsetzung beginnt unter dem Text hinter dem Absender.
- `arena.layout` beginnt mit `arena1`. Es folgen Aktivierung, Aktualisierung
  (500–5000 ms), Seitenwechsel (0 manuell oder 2000–60000 ms), Umschalten
  durch Treffer, Porträt, Seitenmaske und Highlights. Schalter sind 0 oder 1.
  Addiere für die Maske 1 für Teams und Spieler, 2 für Führung und Zeit,
  4 für Rundeninformationen und 8 für persönliche Werte. Danach folgen
  drei Zeilenhöhen in Tausendsteln (150–300) und die fünf Farben für Rot,
  Blau, Titel, Haupttext und Details. Verwende volle Deckkraft. Die Wände
  bleiben Teil der 3D-Szene. Chat und Arena verwenden Klartext.

## Grenzen und Rückfall

Maximal 2048 Byte pro Quelldatei, 639 Byte nach Entfernen von Kommentaren
und Leerraum, 4096 Byte insgesamt einschliesslich Terminatoren pro Modus.
Höchstens 16 Elemente, 24 Zeilen, 160 Zellen pro Definition. Die Zeitwerte
reichen von 0 bis 10000 ms, Überblendungen bis 2000 ms, Verschiebung von
−80 bis 80 und Priorität von 0 bis 99. Das Zeichen # beginnt einen Kommentar.
Ressourcenpfade, Kommandos und externe Schriften werden nicht ausgewertet.
Ein überfüllter Gesamtsatz fällt auf die eingebauten Ansichten zurück.
Server-Replaydateien verwenden weiterhin die eingebauten Ansichten und die
aufgezeichnete Modulrichtlinie. Die Layouts ersetzen keine lokalen HUD-Profile.
