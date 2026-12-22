# OpenVampArena release operations

## GitHub release notes

Keep the official website link immediately below the summary in every release, including patch updates. Use this opening when creating or regenerating a draft.

```markdown
Vamp Arena, Classic Arena and Race for Windows and Linux (x64). OpenArena assets are included.

[Official website](https://openvamparena.95-156-225-8.sslip.io/)
```

Before publishing, check the link in the rendered preview. After publication, verify it on the release page. For Steam chat, share https://github.com/s0ckage/OpenVampArena/releases/latest so the link follows the current stable release.

## Authority and recovery

The project owner is the only publisher. The offline Ed25519 root authenticates narrowly delegated keys, policy updates and the one-time compatibility envelope. The launcher embeds the public key. Each platform release generates a temporary signing key in memory. The root certificate binds project, repository, version, platform and public key. Discard the signing key after packaging. Never sign a key supplied by a build job.

Keep two verified encrypted age backups on independent offline media. Store each recovery code separately in an owner-controlled password manager and keep an independent recovery copy. Keep the decryption tool and a trusted fingerprint offline too. Never send recovery codes in chat or pass secrets on the command line. Do not put signing material in source, artifacts, logs, CI variables or shared build storage.

On a clean computer install Python 3.12 and create an isolated environment. Install cryptography and pyrage from verified distributions using requirements-release.txt. Check the recovery tool against the separately recorded digest. Run the following command from a local interactive terminal. Use a different empty destination per project.

    python -I restore.py BACKUP.age NEW-DIRECTORY

The helper validates the encrypted archive, proves key possession with a fresh challenge, checks the launcher public key and extracts the tools only. Compare the public fingerprint to an independently recorded copy. Keep the encrypted vault for each signing session. The Windows account, old development paths and development services are unnecessary. Check out the matching reviewed source on the new computer. Use the release tools from that revision in tools/ova/launcher for future versions. The vault contains a bootstrap copy for this release.

If a subordinate key is compromised, suspend publication. Revoke the full public key on every affected platform with the command below. Use the key from the signed delegation, never a private key. Always replace a compromised version with a higher version and a fresh key. A client checks the root-signed policy at installation. It rejects revoked keys, rollback, missing policy, expired records and changes to authorized bytes. Clients that have never observed a new policy may see an older valid authorization until expiry. A signed hash binds the exact bytes during this interval. Existing legacy clients cannot enforce new policy until migrated.

    python -B release.py revoke --vault BACKUP.age --platform Windows --key-id PUBLIC_HEX

Loss of the root requires recovery from an authenticated offline copy. A compromised root invalidates the trust chain. Freeze delivery and distribute a newly pinned launcher over an independently authenticated channel. A lost root without backup cannot authorize an in-place replacement. Restore tests should be repeated after each change in tools, platform or storage.

## Preparing 0.9.9.1 and later releases

1. Work from a reviewed clean commit. Read ARCHITECTURE.md. Increment the product version, launchers, helper VERSION, platform resources and docs together. Build unsigned x64 Windows and Linux applications and modules. Keep build jobs separate from authorization. Check all origin records, editable sources, external dependencies, license notices, nested archives and history. Block any private information or unclear rights.
2. Stage complete client files in STAGE/Windows/Client and STAGE/Linux/Client. Stage both Dedicated trees alongside their respective Client trees and preserve executable bits on Linux. Do not include previous inventories, test keys or runtime state. Make Linux packages on a filesystem preserving file mode bits. Use a fresh output path.
3. Run the following commands from tools/ova/launcher. Enter the recovery code only at the hidden interactive prompt.

    python -B test_update_client.py
    python -B test_release.py
    python -B release.py prepare --stage STAGE --out OUT --vault BACKUP.age
    python -B release.py verify --out OUT

4. Test the signed archives with loopback delivery, temporary profiles, old to bridge, bridge to a separately delegated update and rollback. Compare all personal files, run actual binaries and test compatibility on both operating systems. Keep test releases out of GitHub. The initial Client package supports a clean install and migration from the previous launcher. Subsequent versions use Update so legacy clients can still find the bridge. Never overwrite an earlier release. If an old client cannot authenticate a package, reject it.
5. Only after final owner approval, install GitHub CLI, authenticate interactively as the repository owner, confirm repository visibility, require immutable releases and protect branches, tags and workflow permissions. Verify the exact commit is present and the entire history is ready for its intended audience. The following command asks for explicit confirmation and publishes a release. It does not change repository visibility.

    python -B release.py publish --revision REVIEWED_COMMIT --out OUT --vault BACKUP.age

6. Verify every draft asset digest before publishing. Check immutable status and re-download from GitHub. Verify all archive hashes, metadata and clean launches. A failed draft stays private. Never edit published assets. If policy activation fails, publish fresh signed approval for the exact immutable bytes. Keep an independent operator copy of the latest signed policy and its sequence. No CI or build identity may change authority.

## Rolling authorization

After migration, updates use immutable signed inventories and release records plus root-signed per-platform approval in updates/Windows.json and updates/Linux.json. Use the renewal command before 30 days elapse and verify its result. The release record itself is valid for at most 90 days. Deliver a higher release before it expires if an upgrade path is required. Expiry blocks updates, not ordinary play. Keep a correct system clock.

    python -B release.py renew --out OUT --vault BACKUP.age --platform Linux

Use the same procedure for Windows. Check the precise signed record and the current policy before issuing any newer approval. Never drop a revoked key. Versioned packages, fingerprints and metadata are project specific.

## Dedicated updates

Verify the matching signed Dedicated package before unpacking. Use a new version directory, the bundled installer and an independent writable profile per instance. Never install over a live service. Keep map allowlists, configs, ranking banks, match records, replays, records and extensions separate. Back up and verify the current files before migration. Stop one empty instance, start its replacement against an isolated copy, test Pure, the map, public discovery, a real client and the stats reader. Switch only when the checks pass. If any check fails, restore the old binary and its verified data snapshot before restarting. Never merge divergent rank banks. Repeat the checks separately for each remaining instance. Do not expose administrative endpoints or operator credentials.

Use the helper from the currently trusted installation or restored owner kit. Keep its matching update_client.py beside it. Place SHA256SUMS.txt next to the downloaded Dedicated archive.

    python -I -B runtime/server_update.py CURRENT_INSTALLATION ARCHIVE NEW_SIBLING_DIRECTORY

This verifier requires an owner signature and stages only increasing versions for the correct platform. It never restarts a server. The initial transition from the old layout uses the verified full installer from the owner release console. Verify the signature before executing any code from a new archive. Test role 0, grant 2, deny delegation, grant 1 on a protected connection, revoke and reconnect. Test reset only on synthetic ranking data. Confirm archive compatibility before switching services.

### Update a dedicated server

From the running installation, check for an update. To download and verify it, choose a new, unused directory beside the current installation.

**Windows PowerShell**

```powershell
.\runtime\python\python.exe -I -B .\runtime\server_update.py . --check
.\runtime\python\python.exe -I -B .\runtime\server_update.py . --latest ..\OVA-next
```

**Linux with Python 3.11 or later**

```sh
python3 -I -B runtime/server_update.py . --check
python3 -I -B runtime/server_update.py . --latest ../OVA-next
```

The updater accepts newer signed Dedicated builds from stable, immutable releases. A private draft will be skipped. Older installations without this helper need the matching Dedicated package once.

Back up profiles, vote lists, rankings, replays and service settings. Keep writable data outside the program folder. Test the new server on a separate port with a copy of your profile and a matching client. If using private maps, prepare them locally for the new directory with the installer. Wait for the match to end, stop the old service, point it to the new folder and restart with the original external profile. Check map votes and a Pure connection. Keep the previous folder and backup for rollback. The updater never switches or restarts a running service.

For a private review test the signed archive offline with a previous compatible server helper. Never expose draft assets through the stable channel. Verify the matching UI and game package hashes on both platforms before switching any services. Run tests/ova/test_release_intro.py and tools/ova/launcher/test_release.py before building.

### Rebuild title effects

Run python3 tools/assets/build_intro_liquid.py for the flash sprite. Use Blender 3.6 Cycles and the approved effects meshes from ova10.pk3 to render the transparent animation.

    blender -b --factory-startup --python-exit-code 1 -P tools/assets/render_title.py -- frames /path/to/ova10.pk3

Review frames 00 to 48 over the actual title and verify contact at the runner's feet. Place them under gamecode/assets/gfx/openvamparena/impact with the f prefix, from f00.tga to f48.tga. Include stain.tga in the same directory. The render script checks the final support of every rigid fragment. Inspect a side fragment and a central one at the end of their roll. Update only the reviewed digest entries in tools/ova/release_asset_origins.json and repack the UI and game assets. Recheck the silent and blood-disabled paths.

## Download check

Check the loose and embedded audio provenance before signing. A nonportable recipe stops packaging. Prepare fresh inputs from the reviewed sources, then rerun the release tests. Never patch a signed archive in place.

Upload one Client archive per operating system for the initial migration and one Dedicated archive per operating system. Keep a single SHA256SUMS.txt in the same release. Every digest line is followed by a signature-v2 comment. Never reformat these lines. Download the complete draft to an empty directory and run the matching release.py verify procedure before publication. Compare it with the exact source revision, verify that the repository contains only reviewed public history, and test the extracted clients. Publication and policy changes require explicit owner authorization.

## Initial release renewal

For the initial release, renew with the verified Client archives and SHA256SUMS.txt in OUT. Run the renewal command once per platform. This increments the signed sequence without authorizing an Update package. After the first subsequent release, use the current version of the tool with its matching Update files. Never run a baseline renewal against a newer authorization.

## Checks for spectator input and curved walls

Compare first-person next, next, previous with two eligible targets. Check held buttons, team changes, gameplay bindings, menus and replays. On a curved wall compare marks with the same camera and impact coordinates. Check flat faces, inside corners, thin partitions and surfaces marked NOMARKS or NODRAW. Exclude diagnostic modules and test configs from distribution.

## Startup, discovery and package parity

Regenerate the short title cues with tools/ova/build_title_cues.py using the credited source. Verify normal and skipped startup, muted music, return to menu and a fresh process. Test both local asset transitions from the disconnected menu. Check all browser modes with empty servers enabled. Join each mode with the packaged client. Ship matching content including the game UI and client game module for both server platforms and both clients. A startup UI replacement alone cannot deliver in-match changes to a Pure client.

## Map vote and download checks

For each Elimination instance, keep a distinct list of installed arena names
(one name per line, no extension, under 8192 bytes). Select it with
+set g_votemapsfile elimination-pool.cfg and regenerate it when adding or
removing maps. Exclude previews and generated maps. Keep Race on its own
generator and course filters. For faster direct transfers use +set sv_dlRate
500 and verify the advertised value. This server limit is in KiB/s. Actual
throughput depends on latency and loss. Back up the service configuration
and restart only empty instances.

Run test_map_material_supplement.py, test_ql_map_cache.py and
test_ql_cache_recovery.py. Check Call Vote on a clean client including
later pages. Test a custom arena with and without local materials, then
return to a stock arena. Verify OpenArena servers reject optional stock
maps. Check custom previews separately before and after downloading a map.

## 0.9.9.2 update

Use the signed Update archives for existing clients. Publish matching Dedicated
archives for operators. Confirm both launcher policies are available before
rolling out the server gamecode. Keep the same ova11.pk3 on both platforms and
on clients and servers. Preserve operator configuration and generated content.

## 0.9.9.3

Ship the local weapon mesh and material preparation scripts together. Never package generated local game content. Publish signed platform policies only after the immutable archives match their digests.

## Cumulative launcher updates

Ship a full installable Update archive for each platform on every stable release.
The launcher chooses the highest stable matching version and downloads only
that payload after checking the signed channel policy. Never require intermediate
archives. Preserve migration support from the first signed client. Manual checks
show progress, including downloaded bytes and verification and installation phases.

## Preflight for 0.9.9.5

Run test_weapon_clock.py with a C compiler on PATH. Compare Vulkan weapon highlights and check an in-game profile change. Use isolated profiles for editor and import checks. Validate all final signed files and run an upgrade with the previous client before promoting the channel.

Run tools/ova/test_input_timing.py and tools/ova/launcher/test_desktop_editor.py. Verify both providers separately. Run tools/ova/launcher/stage_desktop.py on the unsigned client tree with the project artwork. For Windows supply --runtime with clean CPython 3.12 x64 Tk and Pillow 13 components and --notices with their licenses. For Linux use system Python with Tk and Pillow including ImageTk. Exclude editor dependencies from Dedicated. Match cgame, game and UI hashes across both platforms and roles. Keep a rollback installation and check each server after switching.

Verify that openvamparena/vm/ova_startup.qvm matches vm/ui.qvm in ova11.pk3 in both roles. Run tools/ova/test_factory_motion.py with a native compiler. Check a real map selection page, repeat the input and preset checks and test Shared output. Use a matching engine and game module for point shots. Stage a fresh Dedicated directory. Keep the previous installation available until all six instances report their expected map, mode, Pure state and service restart policy. Match the Race flags to Vamp.

## Desktop header

Run tests/ova/test_launcher_profile.py. Inspect the desktop at 75%, 100%, 125% and 200% scale with the original 2030 by 775 artwork. Confirm there is no rectangular matte or lettering in the gun, that the rear stays visible behind the menu and that the muzzle continues behind the server panel. Repeat with the optional artwork absent.

For 0.9.9.6, compile and run tests/skin_lookup.c with optimizations enabled. Check duplicate names, missing surfaces, model changes and collisions against linear lookup. Build all three renderers. Check idle redraws, wake on input and server refresh.
