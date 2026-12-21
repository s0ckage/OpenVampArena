# Materialparameter und Shaderpfade · OpenVampArena 0.9.8.7

Die nativen Prüfläufe unten nennen ihren jeweiligen Laufzeitcommit. Gemeinsame Vulkan-Funktionen berechnen die lineare Albedo, F0, Schlick-Fresnel, GGX und die korrelierte Smith-Sichtbarkeit. GL2 verwendet für PBR dieselben Modellgleichungen mit der vorhandenen Lightall-Bestrahlungsnormierung.

| Parameter | Vulkan | GL2 | Ausstehende Qualifikation |
| --- | --- | --- | --- |
| Albedo | Die Basistextur des Empfängers liefert nach Parallax die lineare Albedo für die F0-Mischung. Das kompakte SSR-Ziel speichert RGB-F0. | Lightall exportiert RGB-F0 aus der an den Material-UVs gelesenen Basistextur. Generische Empfänger verwenden ihre Basistextur und das vorhandene Profil. | Vollständige Modell- und Beleuchtungsvarianten. |
| Metallic | Gepacktes Grün gewichtet den diffusen BSP-Anteil in sechs Varianten sowie die F0-Mischung für direktes Licht, Welt- und Modellproben und Welt-SSR. | Gepacktes Grün gewichtet Lightall-Diffus und RGB-F0. | Vollständige abgestufte Modell- und Welt-Reihe. |
| Roughness | Gepacktes Rot als Smoothness bestimmt BRDF, Proben-Mip und SSR-Filterung. | Lightall berücksichtigt den Gloss-Workflow. Der SSR-Export bewahrt Roughness im Hilfsziel. | Vorfilterung und winkelabhängige visuelle Übereinstimmung. |
| Reflectivity | Separate Specular-Map liefert explizites dielektrisches F0 für Welt- und Modellbeleuchtung sowie Proben. Der Welt-SSR-Export übergibt den gemischten Wert. | Separate Specular-Map hat im passenden Lightall-Material Vorrang. Der SSR-Pfad übernimmt dessen Ergebnis. | Schwarze, graue und weisse Karten mit allen Lichtfarben und Effektkombinationen. |
| Specular Map | Legacy-Specular behält seine eigene Auswertung. Bei gepacktem PBR ergänzt ein vorhandenes separates Bild den F0-Wert. | Legacy-Gloss und -Specular folgen dem gewählten Workflow. Bei PBR bleibt die separate Reflectivity-Textur verfügbar. | Waffenspezifische und gemischte Legacy-/PBR-Referenzen. |
| F0 | Aus linearer Albedo, Metallic und dielektrischem Reflectivity-Wert gebildet. SSR speichert drei wurzelkodierte 8-Bit-Kanäle. | Lightall berechnet dieselbe Mischung. RGB und lineare Empfängertiefe nutzen das bestehende Halbfloat-Materialziel. | Genauigkeit auf weiteren Geräten und in Fallbacks. |
| Fresnel | Schlick an direktem Licht, Proben und SSR. Die Probe wird als bereits gewichteter Beitrag verrechnet. | Schlick für direktes PBR-Licht, Primärlicht, Probe und spektrales SSR. | Vergleich der tatsächlich ausgegebenen Helligkeits- und Winkelkurven. |
| Normal Map | Berechnete Oberflächennormale kann den SSR-Strahl und dessen Fresnel bestimmen. Das zweikanalige Oktaederformat nutzt einen zusätzlichen Materialkanal bei aktivem Normal Mapping. | Lightall legt die Oktaeder-Normale im optionalen RG16F-Ziel ab und der Kompositor prüft die Empfängertiefe. | Vulkan-Proben mit Fog und Varianten dynamischer Modell-Empfänger. |
| Height Map und Parallax | Statische Weltbeleuchtung, Direktlicht, Weltproben und SSR wählen verschobene Material-UVs. Die BSP-Lightmap behält ihre eigenen UVs. | Lightall verschiebt die Material-UVs vor Abfragen und Export. | Modellproben und eingeschränkte Descriptor- und Stencil-Pfade. |
| Material-AO | Explizites AO hat im gebackenen Weltpfad Vorrang. Seit 5837f13b fliessen explizites Modell-AO und der gepackte Fallback in dieselbe diffuse Umgebungsgewichtung. Die optionale Textur wird an den Material-UVs ausgewertet. | Explizites AO kann den gepackten Fallback ersetzen. Die bestehende Lightall-Stufe liest die Textur an den Material-UVs. | Vollständiges Modell-, Nebel- und Geräte-Readback. |
| Emissive | Getrennte additive Stufe. | Eigene Emissionsstufe oder Lightall-Eingang. | Identische Beispiele für Modelle, Waffen, HDR und Bloom. |
| Lightmap | Die gebackene diffuse Bestrahlung bleibt beim Zusammensetzen der Reflexionsanteile erhalten. | Lightall ergänzt die indirekte spiegelnde Beleuchtung über der vorhandenen gebackenen Beleuchtung. | Absolute Übereinstimmung der Helligkeitsverteilung auf gleichen BSPs. |
| Gebackene Lichtrichtung | Deluxe-Richtung arbeitet mit der Normal Map in den passenden Weltstufen. | Lightall wertet Deluxe-Richtung und Normal Map aus. | Kombinierte Prüfreihe mit gleicher Rauheit, AO und allen MSAA-Stufen. |
| Direkte Beleuchtung | GGX und Smith mit Schlick sowie getrennter diffuser Gewichtung im PBR-Pfad. | Korrelierte Smith-Sichtbarkeit und GGX mit separater direkter und ambienter Gewichtung. | Visuelle Intensitäts- und Lichtfarbenreihen. |
| Indirekte Beleuchtung | Gebackener Diffusanteil, lokale Glanzprobe und bildraumbasierte Glanzreflexion. | Lightall-Ambient, Cubemap und SSR-Komposition mit linearer F0. | Vollständige optische und messtechnische Parität. |
| Reflexionsproben | Der bereits gewichtete Beitrag und seine Tiefenkennung liegen bei unterstützter Konfiguration im selben SSR-Ziel. Bei unsicherer Zuordnung bleibt der vorhandene Probenbeitrag erhalten. | Lightall exportiert den bereits gewichteten Beitrag und deckt Teilpixel anhand der MSAA-Kennung ab. | Weitere Nebel-, Geräte-, Objekt- und Materialkombinationen. |
| SSR | Getrennte Eingänge für RGB-F0 des Empfängers und Szenenstrahlung am Treffpunkt. Der gewichtete Treffpunkt ersetzt anteilig den verifizierten Probenanteil. | Getrennte Eingänge für RGB-F0 und Szenenstrahlung. Die Komposition berücksichtigt die RGB-F0-Gewichtung in linearem Raum. | Weitere dynamische Oberflächen und vollständige Effektmatrix. |

Vulkan nutzt das bestehende SSR-Ziel mit vier Byte pro Sample ohne Proben und Normale. Normale und Proben verwenden nur bei aktivem Pfad und ausreichendem Budget weitere Kanäle. GL2 ergänzt sein bestehendes Materialziel bei verfügbarer Hardware um die Rauheit beziehungsweise Rauheit und Probe. Das zweikanalige Normalenziel wird nur bei aktivem Normal Mapping und ausreichenden MRT- und Speichergrenzen angelegt. Beide Renderer behalten die bestehenden Draws und die Geometrie-basierte Rückfallstufe.

Auf der RX 5700 erzeugten zwei vollständig metallische Böden mit identischem Schwarzbild bei ausgeschaltetem SSR und identischem SSR-Treffmotiv je nach Basistextur rote oder blaue Reflexionen. Beide Renderer bestätigten MSAA aus, 2×, 4× und 8×. Die Schwarz-/Grau-/Weiss-Reihe veränderte die Antwort dielektrischer Böden. Die Bildhelligkeit ist rendererabhängig. [F0- und MSAA-Nachweis für 0f78af4b](D:/OVA-release-work/ova0987-spectral-f0-r3-native/material-qualification.json)

Die getrennte Probe mit vorhandener lokaler Beleuchtung zeigt den Ersatz eines Probeanteils bei weiterhin aktivem SSR. Im Vulkan-Messfenster nimmt der rote Probeanteil beim Einschalten des SSR ab. Bei gleichem Treffmotiv ohne Probe nimmt Rot zu. Die Aufnahmen wurden bei tatsächlich aktivem MSAA aus, 4× und 8× erstellt. [Kombinationsnachweis für fec7c0a9](D:/OVA-release-work/ova0987-spectral-f0-r2-combined/combined.json)

Die reine Normal-Map-Änderung in 135090b2 beeinflusste bei MSAA aus, 4× und 8× in jedem Renderer mindestens 81’203 Pixel des Bodenbereichs. Bei ausgeschaltetem SSR waren die jeweiligen Kontrollbilder pixelgleich. [Normal-Map-Nachweis](D:/OVA-release-work/ova0987-takeover-r5-normals/normal-qualification.json)

Auf 414407ee war das neutrale Bodenbild bei deaktiviertem AO pixelgleich. Authored Weiss setzte sich in Vulkan und GL2 gegen den gepackten dunklen Kanal durch. Der gepackte Kanal ohne separates Bild und eine explizite schwarze Karte beeinflussten je 93’799 Bodenpixel. [AO-Nachweis](D:/OVA-release-work/ova0987-414407ee-native-effects/ao/occlusion.json)

Bei MSAA aus bestätigten zehn native Vulkan-Fälle auf 5837f13b den Modellpfad mit und ohne explizites F0. Die schwarze AO-Textur und der gepackte dunkle Kanal beeinflussten innerhalb der Modellmaske dieselben Pixel. Die explizite weisse Textur hatte Vorrang vor dem gepackten dunklen Kanal und blieb dort pixelgleich zur AO-aus-Kontrolle. Bei AO aus wurde die explizite Textur nicht geladen. [Modell-AO-Nachweis](D:/OVA-release-work/ova0987-model-ao-proof/run-1797455464968140000/receipt.json)

Der Quellstand af0f43e0 trägt die Normal Map auch bei Vulkan-Proben mit Fog über einen eigenen Descriptor. Geräte unter dem nötigen Descriptor-Limit behalten dort den geometrischen Probenpfad. Auf e4dc8954 blieben bei MSAA aus die beiden Kontrollen ohne Probe pixelgleich. Die Probe veränderte mit der Normal Map 104’926 Pixel des mittleren Bildbereichs. Bei kombinierten Proben und SSR mit effektivem 4× MSAA waren es 105’184. [Nativer Probe- und Fog-Nachweis](D:/OVA-release-work/ova0987-e4dc8954-fog-probe/fog-normal-proof.json)

## Getrennte Materialfunktionen im GL2-Lightall

Seit `0c59a454` verarbeitet GL2 gepacktes PBR unabhängig von einer
separaten Specular Map. In der nativen GL2-Weltprobe beeinflussten
die Variationen von Metallic und gepacktem AO bei 4× MSAA jeweils
93’799 Bodenpixel, obwohl Specular- und Normal-Maps abgeschaltet
waren. PBR aus blieb im Vergleich mit dem früheren Renderer
pixelgleich. Bei animierter MD3-Geometrie mit aktiver Normal Map
dunkelten gepacktes AO und explizites Schwarz bei 4× MSAA alle 208
Pixel im Modellausschnitt ab. Explizites Weiss hatte Vorrang und
blieb pixelgleich zu AO aus.
[Weltprobe](D:/OVA-release-work/ova0987-gl2-independent-packed-proof/world-1797459074875644400/receipt.json) ·
[Modellprobe](D:/OVA-release-work/ova0987-gl2-independent-packed-proof/fixed-1797459119817825800/receipt.json)

Das Windows-Clientarchiv von `0c59a454` lieferte bei effektivem 4× MSAA
zehn Vergleichsszenen. Mit abgeschalteter separater Specular Map
bestimmte die Albedo der roten und blauen Metalle die dominante
Reflexionsfarbe in Vulkan und GL2. Der Befund blieb über pixelgleiche
SSR-aus-Kontrollbilder reproduzierbar. Mit eingeschalteter separater
Specular Map stieg die spiegelnde Antwort beim Wechsel Schwarz,
Grau und Weiss in beiden Renderern. Die absoluten Helligkeitswerte
unterscheiden sich in dieser Szene. Weitere Licht- und
Materialkombinationen behalten den Status aus der Matrix oben.
[Archivbasierter F0- und Reflectivity-Nachweis](D:/OVA-release-work/ova0987-spectral-0c59a454-archive/material-qualification.json)

## Gebackene Beleuchtung, animierte Geometrie und MSAA

GL2 wertet im animierten MD3-Vertexpfad die Height Map mit und ohne
PBR aus. Der Nachweis verwendet zwei interpolierte Posen einer
originalen Angelyss-Geometrie. Bei Parallax aus blieben die
Kontrollbilder pixelgleich. Gepacktes PBR verwendet den authored
Smoothness-Kanal unabhängig von `r_glossType`. Die drei getesteten
Legacy-Modi ergaben dafür identische Bilder. Legacy-Specular behielt
die bisherigen Bildhashes und die Wirkung seiner Gloss-Einstellung.
[MD3-Parallax und Roughness](D:/OVA-release-work/ova0987-gl2-gloss-parallax-proof/qualifikation.md)

Die Vulkan-SSR-Komposition kombiniert nach Abzug des verifizierten
Probeanteils die verbleibende Szenenbeleuchtung und das mit Fresnel
gewichtete Treffsignal in linearem Raum. Die Rückkodierung erfolgt
vor der räumlichen Gewichtung der SSR-Überdeckung. Die Kontrollbilder
mit ausgeschaltetem SSR sind pixelgleich. Mit aktivem SSR ersetzt
der Treffer einen Teil der Probe, geprüft auf `61e2be14` bei MSAA
aus, 4× und 8× auf der RX 5700.
[Probe- und SSR-Sichtnachweis](D:/OVA-release-work/ova0987-spectral-61e2be14-archive/combined.json)
