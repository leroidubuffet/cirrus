# Plugin identity

These values identify Cirrus to every host. ADR 0004 requires that they never change after the first public release, or saved sessions stop recalling.

Status: provisional until the first release. Freeze them then by removing this line.

| Field | Value | Where it is set |
| --- | --- | --- |
| Product name | Cirrus | `plugin/CMakeLists.txt` |
| Manufacturer code (AU, AAX, VST3) | `Crrs` | `PLUGIN_MANUFACTURER_CODE` |
| Plugin code (AU, AAX, VST3) | `Cms1` | `PLUGIN_CODE` |
| AU type | `aufx` (effect) | `AU_MAIN_TYPE` |
| Bundle ID (macOS) | `io.github.leroidubuffet.cirrus` | `BUNDLE_ID` |
| CLAP ID | `io.github.leroidubuffet.cirrus` | `CLAP_ID` |
| VST3 class ID | Derived by JUCE from the manufacturer and plugin codes | |
| State schema version | 3 (1: none; 2: chain parameters, #24; 3: destination, #25) | `CirrusProcessor::stateSchemaVersion` |

Check the AU locally with `auval -v aufx Cms1 Crrs`.
