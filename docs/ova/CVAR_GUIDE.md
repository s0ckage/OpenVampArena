# OVA-CVAR-Guide

## Matchende und Export

Unter Game → General lassen sich Match Highlights und Download Match Replay unabhängig voneinander schalten.
Enter öffnet während eines Highlights die Auswahl. Links und rechts wechseln zwischen Ja und Nein, Enter bestätigt und Escape bricht die Auswahl ab. Ohne offene Auswahl führt die Leertaste direkt zur Rangliste mit den bisher gezeigten Clips. Escape beendet die Wiedergabe.

Mit 1 bis 3 markierst du verfügbare Clips. Links und rechts ändern das Grafikprofil nur für den Export. Enter startet den Export ausgewählter Clips. Escape schließt das Fenster. Ein gestarteter Export läuft im Hintergrund weiter.

- `cl_ovaAdvancedExport 0` zeigt die kompakte Auswahl. Das MP4 enthält den Spielton und läuft mit normaler Geschwindigkeit bei 1080p60 ohne HUD und Fadenkreuz. Mit `1` sind die zusätzlichen Exportoptionen verfügbar.
- `g_playerCylinders 1` verwendet Zylinder und Kopf für direkte Waffentreffer. `0` verwendet die Q3E-Box. Die Bewegungskollision bleibt in beiden Fällen eine Box. Für die Abstimmung muss der Server `/hitbox/` in `g_voteNames` zulassen. Die Befehle sind `callvote hitbox ql` und `callvote hitbox q3e`.

## Netzwerk

| Einstellung | Wert und Funktion |
| --- | --- |
| `sv_fps` | 100 Server-Ticks pro Sekunde im Standardprofil. |
| `snaps` | 100 Snapshots pro Sekunde als Ziel im Standardprofil. Der Dedicated begrenzt das Ziel auf seinen Servertakt. |
| `rate` | 100000 Byte/s als Profilwert. Explizite Server-Bandbreitengrenzen können die tatsächlich gesendete Rate beeinflussen. |
| `cl_maxpackets` | 125 Usercmd-Pakete pro Sekunde als Obergrenze für aktive UDP-Spielverbindungen. |
| `cl_timeNudge` | 0. |
| `cl_packetdup` | 0 bis 5. Standard 1. In den Netzwerkeinstellungen unter **Repeat input packets**. |

Das ausgelieferte Netzwerkprofil sperrt `sv_fps`, `snaps`, `rate`, `cl_maxpackets` und `cl_timeNudge`. `cl_packetdup` bleibt einstellbar.

Mit `cl_packetdup 0` enthält das nächste Paket die seit dem letzten Versand neu erzeugten Eingaben. Mit 1 wiederholt es zusätzlich Eingaben aus dem vorigen Paketintervall. Die Werte 2 bis 5 schliessen entsprechend mehr frühere Intervalle ein. Die Einstellung erhöht die Nutzlast. Unter Paketverlust können spätere Pakete dadurch fehlende Eingaben nachliefern. Der Grenzwert von 32 Usercmds pro Protokollnachricht bleibt aktiv. Bei 1000 FPS kann deshalb der älteste Teil der angeforderten Historie ausfallen.

## Grafik und Speicher

- `com_maxfps` begrenzt die Client-Bildrate auf 30–1000 FPS. Standard 250. Der Wert 0 hebt das Limit des Engine-Timers auf. Das FPS-Limit steht unter **Graphics → Performance**.
- `com_maxfpsUnfocused` und `com_maxfpsMinimized` setzen eigene Limits für den Hintergrund und das minimierte Fenster. Beide übernehmen mit 0 das normale Limit. Separate Werte liegen zwischen 30 und 1000 FPS.
- `com_busyWait` bietet im Grafikmenü Hybrid (0), Active (1) und Passive (2). Standard ist Hybrid.
- `com_priority` stellt unter Windows Normal (0), Above normal (1) oder High (2) ein. Standard ist High. Linux bietet dieses Windows-Steuerelement nicht an.
- `r_lowLatency` speichert den angeforderten Modus. 0 schaltet ihn aus, 1 wählt Auto, 2 Native OVA, 3 NVIDIA Reflex und 4 AMD Anti-Lag 2. Standard ist Auto. Die Herstellerpfade erfordern Vulkan sowie passende GPU- und Treiberunterstützung. Auto verwendet derzeit Native OVA.
- `r_lowLatencyActive` meldet den tatsächlich aktiven Modus. `r_lowLatencyCapabilities` und `r_lowLatencyFailed` melden erkannte Herstellerpfade und Initialisierungsfehler. Das Grafikmenü und der Befehl `lowLatencyStatus` zeigen Anforderung und aktiven Modus getrennt.
- `r_fbo` steuert im Vulkan-Grafikmenü den Offscreen-Framebuffer. Der Wechsel erfordert einen Renderer-Neustart. Bloom, Farbkorrektur und Schärfung setzen ihn voraus.
- `r_parallaxMapping 1` aktiviert in Vulkan nach dem Renderer-Neustart die UV-Verschiebung für deckende, diffus beleuchtete Modelle mit `stage normalParallaxMap` oder `stage bumpParallaxMap`. Die lineare RGBA-Textur enthält in RGB die Tangentennormale und in Alpha die Höhe (Weiss liegt auf der Oberfläche). `r_normalMapping` aktiviert die Datentextur. Die Parallax-Tiefe `r_baseParallax` hat in Vulkan und OpenGL 2 den Standardwert `0.002` (Normal und Visibility). Cinema verwendet `0.003`. Mit `0` entfällt die Verschiebung. Nach einer Änderung über die Konsole `vid_restart` ausführen. `r_vkParallaxActive` meldet entsprechende Draws im letzten Weltbild.
- `r_pbr` aktiviert die Verarbeitung von PBR-Materialien nach einem Renderer-Neustart. Die zusätzliche Shader-Stufe `stage pbrMap` verwendet eine linear gespeicherte Datentextur mit Glätte in Rot (Rauheit = 1 − Rot) und Metallanteil in Grün. Die Farbtextur liefert die Grundfarbe. Vulkan unterstützt diese Stufe auf deckenden, diffus beleuchteten Modellen und meldet sichtbare Nutzung über `r_vkPbrActive`. GL2 verwendet die Stufe im PBR-Modus mit aktivem `r_specularMapping`. GL1 zeichnet die normale Farbstufe.

- `cg_ovaMissileTrail` wählt den Schweif gemeinsam für Raketen und Granaten. 0 schaltet ihn aus (Standard), 1 wählt den normalen Rauch, 2 den schmalen Rauch und 3 den Feuerschweif. Der Regler „Opacity“ in Graphics → Motion passt bei den Stilen Thin Smoke und Fire jeweils deren Deckkraft an. Die Werte bleiben beim Stilwechsel erhalten. Die Standards sind 65 Prozent für schmalen Rauch und 75 Prozent für Feuer. Änderungen gelten ohne Renderer-Neustart.
- `cg_ovaArenaDisplays` schaltet die Tafelinhalte im Spiel und im Replay. Standard 1. Änderungen gelten sofort. Kopfporträts zeigen die zum Spieler gehörende Figur. Brightskin verwendet den aktuellen Kopf-Farbton. Two-Tone verwendet die Default-Skin des Modells.
- `cg_ovaArenaHighlights` schaltet die stumme Tafelwiedergabe in der Intermission. Standard 1. Bei ausgeschalteter Option laufen die Statistiken weiter. `cl_ovaArenaReplaySupported` meldet die aktuelle Renderer-Unterstützung. Fähige Clients laden bis zu drei vom Server sortierte Ausschnitte über das Match-Ticket.
- `cl_ovaLiveHighlights` schaltet die automatische Teilnahme am Play of the Match frei. Standard 1. Der Replay-Ticket-Dienst stellt den Download bereit.
- `com_hunkMegs` hat im Client 256 MiB als Standard und Untergrenze. Bei erschöpftem Hunk nennt der Client die erforderliche Mindestgrösse für die betroffene Anforderung. Eine Änderung gilt beim nächsten Clientstart. Der Vergleich mit 1024 MiB steht im [Hunk-Bericht](qa-beta-p0-0.9.8.6.md).
- `r_vulkanPipelineCache` steuert den lokalen Vulkan-Pipelinecache. Standard ist 1. Der Renderer liest und schreibt bis zu 4 MiB je GPU-Modell. Geänderte Treiber-UUIDs oder beschädigte Dateien führen zu einem leeren Cache. Der Schalter gilt ab dem nächsten Renderer-Neustart.

## Erhaltener Schaden

Die Regler stehen im Bereich HUD der Spieleinstellungen. Die Anzeige verwendet den vom Server aufgezeichneten Lebenspunktverlust und die aktuelle Position und Skalierung der Lebensanzeige.

| CVAR | Wirkung |
| --- | --- |
| `cg_receivedDamage` | Erhaltene Schadenswerte anzeigen. Standard 1. |
| `cg_receivedDamageColor` | OVA-Palettenname oder RGB-Notation `#RRGGBB`. Standard `#ff3030`. |
| `cg_receivedDamageSize` | Schriftgrösse von 8 bis 40. Standard 20. |
| `cg_receivedDamageAlpha` | Deckkraft von 0 bis 1. Standard 1. |
| `cg_receivedDamageDuration` | Dauer in Millisekunden von 150 bis 2000. Standard 700. |
| `cg_receivedDamageTravel` | Aufwärtsweg von 0 bis 120 HUD-Einheiten. Standard 42. |

## Replay

| Einstellung | Wert und Funktion |
| --- | --- |
| `cl_ovaReplayDistance` | Chase-Distanz von 40 bis 240 Spieleinheiten. Standard 80. Mit dem Mausrad in der Chase-Kamera einstellbar. |
| `cl_ovaReplayHUD` | Spiel-HUD bei der Wiedergabe. Standard 1. |
| `cl_ovaReplayCaptureHUD` | Spiel-HUD in der Aufnahme. Standard 1. |
| `cl_ovaReplayAnnouncer` | Announcer-Kanal während des Replays. Standard 1. |
| `cl_ovaReplayPreFrag` | Vorlauf einer Frag-Sequenz. Standard 5 Sekunden. Bereich 0 bis 30. |
| `cl_ovaReplayPostFrag` | Nachlauf einer Frag-Sequenz. Standard 3 Sekunden. Bereich 0 bis 30. |
| `g_debugDamage 2` | Serverseitige Diagnose für einen isolierten Prüfstand. Protokolliert unter anderem Schwierigkeit, Sequenz, Bildausschnitt und Abzüge bei direkten Highlight-Kandidaten sowie verworfene Zielbewegung. |
| `cl_aviFrameRate` | Aufnahmebildrate für AVI und MP4 von 1 bis 1000. Standard 25, bei Aufnahmestart übernommen. Die Zeit für das Erstellen der MP4 hängt von Auflösung, Szene und Encoder ab. |
| `cl_mp4Height` | MP4-Ausgabehöhe. 0 verwendet die Renderauflösung. Positive Werte bis 2160 werden für YUV 4:2:0 auf eine gerade Höhe angepasst. Die Breite folgt dem Seitenverhältnis. |
| `cl_mp4Quality` | MPEG-4-Qualitätsfaktor 2 bis 20. Kleinere Werte ergeben höhere Qualität. Standard 3. |
| `cl_mp4Hardware` | 1 prüft AMF/NVENC unter Windows oder VA-API unter Linux und fällt bei fehlender Unterstützung auf Software zurück. 0 startet direkt den Software-Encoder. Standard 1. |
| `cl_mp4EncoderActive` | Schreibgeschützter Name des aktiven Video-Encoders während einer MP4-Aufnahme. |
| `r_ovaDeviceLocalFreeMiB` | Letzte mit Vulkan gemessene freie Kapazität im grössten gerätelokalen Heap. Null ist auch der Startwert, solange keine Treiberauskunft vorliegt. |
| `r_ovaRenderbufferFreeMiB` | Letzte optionale OpenGL-Speicherschätzung für Renderpuffer. Null kann auch bedeuten, dass der Treiber keine Schätzung bereitstellt. |
| `r_ovaMSAAActive` | Tatsächlich aktive MSAA-Samplezahl. Null bedeutet ausgeschaltet. |
| `cl_mp4Encoder` | Absoluter Pfad zu einer separat installierten FFmpeg-Datei. Ein leerer Wert sucht FFmpeg in `PATH` und anschliessend im Clientordner unter `tools/ffmpeg.exe` in Windows beziehungsweise `tools/ffmpeg` in Linux. |

Die Anzeige- und Audiooptionen werden unabhängig voneinander gespeichert. Replays verwenden die normalen Movement-Bindings für Free Flight. [Replay-Aufnahme und Prüfstand](replay-recording.md)

## Grafikeffekte und Nachbearbeitung

| Effekt | Einstellung | Unterstützter Pfad |
| --- | --- | --- |
| Bewegungsunschärfe | `r_motionBlur`, `r_vkMotionBlur`, `r_motionBlurStrength` | GL2 braucht HDR und Postprocess. Vulkan braucht `r_fbo 1` und einen abtastbaren Tiefenpuffer. Der Vulkan-Renderer registriert den Schalter mit 1, die gemeinsame Stärke mit 50. Der Vulkan-Schalter erfordert einen Renderer-Neustart. `r_vkMotionBlurReady` meldet die Verfügbarkeit. `r_vkMotionBlurActive` meldet die Anwendung bei stetiger Kamerabewegung. |
| Screen-Space Reflections | `r_screenSpaceReflections`, `r_vkScreenSpaceReflections`, `r_screenSpaceReflectionStrength` | Spiegelt beleuchtete, sichtbare Geometrie aus Szenenfarbe und Tiefe auf nach oben gerichteten Flächen. Standardstärke 50, Bereich 0 bis 100. GL2 benötigt Postprocess und einen Szenen-FBO, üblicherweise mit HDR. Vulkan benötigt `r_fbo 1` und abtastbare Welt-Tiefe. `r_gl2ReflectionsActive` und `r_vkReflectionsActive` melden die Anwendung. |
| SSR-Materialdaten | `r_vkSSRMaterialData`, `r_vkSSRMaterialDataActive`, `r_gl2SsrMaterialActive` | Vulkan verwendet auf geeigneter Hardware den Materialpuffer standardmässig. GL2 zeichnet Daten sichtbarer deckender Materialflächen bei aktivem SSR auf. Die Active-Werte zeigen eingereichte Materialdaten an. Fehlende Werte verwenden Roughness 0,65, Reflektivität 0,10 und Metallic 0,00. |
| Depth Haze | `r_depthHaze`, `r_vkDepthHaze`, `r_depthHazeStrength`, `r_depthHazeStart`, `r_depthHazeEnd`, `r_depthHazeDensity` | Schwarze atmosphärische Abdunkelung im bestehenden Postprozess. Standardmässig aus. Stärke 45, Start bei 1024 Welteinheiten, Ende 0 für den kartengesteuerten Übergang und Dichte 0,85. Dichte null deaktiviert den Effekt. Die Active-CVARs melden die Anwendung im letzten Weltbild. |
| Far DOF | `r_depthOfField`, `r_vkDepthOfField`, `r_depthOfFieldStrength`, `r_dofFocusDistance`, `r_dofTransitionDistance` | GL2 braucht HDR und Postprocess. Vulkan braucht `r_fbo 1` und abtastbare Welttiefe. Stärke 35, Fokus 0 für das Ansichtsprofil und ein weicher Übergang über 4000 Welteinheiten. Die ersten 256 Welteinheiten bleiben auch bei verkürzter manueller Fokuseinstellung scharf. Der Vulkan-Schalter erfordert einen Renderer-Neustart. `r_vkDepthOfFieldReady` und `r_vkDepthOfFieldActive` melden Verfügbarkeit und Anwendung. |
| Far-DOF-Optik | `r_dofFocalLength`, `r_dofFStop` | Virtuelle Brennweite 24 bis 100 mm und Blendenwert f/1,4 bis f/16. Standard 50 mm bei f/4. Längere Brennweite oder weiter geöffnete Blende vergrössert den Unschärferadius im Hintergrund. |
| Virtuelle Bewegungsbelichtung | `r_motionBlurExposureMs` | Unabhängig von der bestehenden Stärke. Standard 8,33 ms, Bereich 0 bis 32 ms. Null schaltet die Kamerabewegungsunschärfe aus. |
| Vulkan-Kontaktschatten | `r_vkContactShadows`, `r_vkContactShadowStrength` | Vier kurze Tiefenabfragen entlang der Sonnenrichtung. Der Schattenanteil blendet zwischen 440 und 780 Einheiten aus. Der Standardwert ist 28. `r_vkContactShadowsActive` meldet die Anwendung. Die baked Lightmap bleibt die Grundlage der Kartenbeleuchtung. |
| Bloom | `r_bloom` | GL1 und Vulkan benötigen `r_fbo 1` und verwenden `r_bloom_intensity` und `r_bloom_threshold`. GL2 benötigt HDR und Postprocess und verwendet `r_bloomStrength` und `r_bloomThreshold`. `r_gl1BloomReady` und `r_gl2BloomReady` zeigen die Verfügbarkeit. `r_gl1BloomActive` und `r_gl2BloomActive` melden die Anwendung im jeweiligen Renderpfad. |
| Vulkan Float HDR | `r_hdr`, `r_vkFloatHDRActive` | `r_hdr 1` aktiviert RGBA16F für Szenenfarbe und Bloom mit `r_fbo 1`, sofern Format-, MSAA- und Speicherbedingungen erfüllt sind. Der Standardwert ist 0. Die Änderung erfordert einen Renderer-Neustart. `r_vkFloatHDRActive` zeigt das tatsächlich aktive Format. |
| Tone Mapping | `r_toneMap`, `r_vkToneMap` | GL2 braucht HDR und Postprocess. Automatische Belichtung ist separat einstellbar. Vulkan komprimiert bei `r_vkToneMap 1` die hellen Ausgabewerte mit `r_fbo 1`. Der Vulkan-Renderer registriert den Schalter mit 1. Die Einstellung gilt auch für MP4. |
| Farbkorrektur | `r_colorGrade` | Vulkan mit `r_fbo 1` und GL2 mit HDR und Postprocess. 0 aus, 1 wärmer, 2 kühler, 3 Cinema, 4 Technicolor. `r_cinemaStrength` regelt Cinema und Technicolor. Beide begrenzen sehr kräftige Farben im fertigen Bild und lassen sich mit Bloom kombinieren. |
| Adaptive Schärfung | `r_adaptiveSharpening` | Vulkan mit `r_fbo 1` und GL2 mit HDR und Postprocess. Stärkt Details mit lokaler Kontrastbegrenzung. |
| Materialnormalen | `r_normalMapping` | Vulkan und GL2 mit geeigneten Normal-Maps. Vulkan verwendet die Maps auf deckenden, diffus beleuchteten Modellen und im separaten dynamischen Lichtpass auf vorbereiteten opaken BSP-Flächen. Die Einstellung benötigt einen Renderer-Neustart. `r_vkNormalMapActive` und `r_vkWorldNormalMapActive` melden die jeweiligen Draw-Pfade. |
| Materialglanz | `r_specularMapping` | Vulkan und GL2 mit geeigneten Specular-Maps und Renderer-Neustart. `r_vkSpecularMapActive` und `r_gl2SpecularMapActive` zeigen die Nutzung im letzten Weltbild. GL1 verwendet die gebackene Darstellung. |
| Ambient Occlusion | `r_ssao`, `r_vkSSAO` | GL2 benötigt Postprocess und Depth Prepass. `r_ssaoFramebufferReady` meldet den GL2-Zielpuffer. Vulkan benötigt `r_fbo 1`, abtastbare Welt-Tiefe. Vulkan-Standard 1. `r_vkSSAOReady` meldet die Verfügbarkeit und `r_vkSSAOActive` die Anwendung. Die Optionen werden beim Renderer-Neustart übernommen. |
| Dynamische Lichter | `r_dynamiclight` | Schalter unter Game → Effects. |
| Raketen- und Granatenspuren | `cg_ovaMissileTrail`, `cg_ovaThinTrailOpacity`, `cg_ovaFireTrailOpacity` | Gemeinsame Schweifwahl und Deckkraft für den ausgewählten Stil unter Graphics → Motion. |
| Partikeleffekte | `cg_wallSparkDensity`, `cg_goreBloodParticles` | Game → Effects bietet **Spark Amount** und **Blood Particles** separat an. Die Blutpartikelzahl reicht von 0 bis 64. Standard 28. 0 schaltet die entsprechenden Blutpartikel-Emitter aus. |
| Blood Events | `cg_hitBlood` | Hit Blood unter Game → Effects steuert das klientseitige Trefferblut separat. `com_blood` bleibt der serverseitig mitgelesene Legacy-Schalter mit breiterer Wirkung. |
| Gibbing | `cg_gibs` | Separater Schalter unter Game → Effects. Standard 1. `cg_gibStyle` und `cg_gibQuantity` steuern Stil und Menge. |
| Decals | `cg_marks` und `cg_bloodDecals` | Einschlagmarken und Blutmarken haben getrennte Schalter. |
| Arena-Display-Replays | `cg_ovaArenaHighlights` | Schalter in Graphics bei verfügbarer Replay-Unterstützung. `cg_ovaArenaDisplays` schaltet die Anzeigen selbst. |

Bei Vulkan können Tiefeneffekte mit MSAA laufen, wenn der Treiber einen geeigneten Depth Resolve unterstützt und die Grafikspeichergrenze eingehalten wird. `r_ovaMSAAActive` zeigt die wirksame Stufe. Wenn der Depth Resolve fehlt, bleiben die Tiefeneffekte mit MSAA aus aktiv und `r_vkMSAADepthResolveUnavailable` meldet den Fallback.

Vulkan meldet die Verfügbarkeit mit `r_vkPostEffectsReady`. `r_vkBloomActive`, `r_vkColorGradeActive`, `r_vkSharpeningActive` und `r_vkToneMapActive` beschreiben die zuletzt eingereichte Bildausgabe. Bei Bloom-Stärke null überspringt Vulkan die Bloom-Pässe. Die gespeicherte Bloom-Anforderung bleibt erhalten.

Die GL2-Statuswerte `r_gl2DepthOfFieldActive`, `r_gl2MotionBlurActive`, `r_gl2ColorGradeActive`, `r_gl2SharpeningActive`, `r_gl2ToneMapActive` und `r_gl2SsaoActive` geben den zuletzt gezeichneten Weltframe wieder. `r_gl2PostEffectsReady` zeigt die Verfügbarkeit der gemeinsamen HDR-Nachbearbeitung. Das Grafikmenü zeigt die Abhängigkeiten und den vom Renderer gemeldeten Zustand an der jeweiligen Einstellung.

GL1 bietet die gemeinsamen Spiel- und Effektoptionen. Die oben genannten speziellen Postprocess-Pfade setzen GL2 oder Vulkan voraus. Graphics kennzeichnet Ressourcenabhängigkeiten und richtet neu gewählte Framebuffer bei Bedarf über den Renderer-Neustart ein. Siehe [Prüfnachweise der einzelnen Renderpfade](../../TESTS.md).

## Generierte Karten und Race

- `sv_ovaMapGenerate 1` schaltet serverseitige Generierung mit laufendem Worker frei. Standard 0. Race benötigt für `callvote randommap [ID]` die Freigabe `randommap` in `g_voteNames`. Erlaubt ein Elimination-Server dort `map`, kann `callvote map <Arena-ID>` eine konkrete generierte Arena anfordern.
- Die frühere Zufallsauswahl aus einem DM-Map-Pool ist entfernt. Für feste Rotation gilt `nextmap`. Eine kuratierte Auswahl bleibt über `votenextmap` verfügbar.
- `g_raceRecords` speichert persistente Bestzeiten standardmässig unter `race-records` im aktiven Serverprofil. Erlaubt sind der Standardpfad und Unterordner davon. Ein leerer Wert deaktiviert die persistente Speicherung. Die Einstellung wird beim nächsten Kartenstart übernommen.

Race 46 und 60 ordnen neue Bestzeiten der Map-ID, der Kollisionssignatur und den geltenden Regeln zu. Der unabhängig neu erzeugte BSP darf sich in den Renderdaten unterscheiden. Race 44 behält den vorhandenen BSP-basierten Rekordschlüssel.

Die Grössenwahl, die Reproduktion per Map-ID und der Workerstart stehen in der [Anleitung für generierte Karten](../../tools/ova/mapgen/RANDOM-MAPS.md).

Der Konsolenbefehl `replayDownload highlight` verwendet das letzte abgeschlossene Match-Ticket des Profils und prüft die kurze Replay-Datei per SHA-256. Der Befehl ist in der Intermission oder im Hauptmenü verfügbar. [Replay-Wiedergabe](replay-recording.md)
