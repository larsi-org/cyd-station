// SensorsStation: one larsi.org sensors location (larsi.org/sensors/) on a Cheap Yellow Display.
//
// On first boot, or whenever no saved Wi-Fi network connects, the board opens an access point
// named "CYD-Station-Setup-XXXXXX": join it and pick a network. Once connected, the screen shows
// "Config: <ip>"; visit that address to pick the location, the display mode and the graphs. The
// Server Root defaults to https://larsi.org/api/sensors/ (any server with the same endpoints
// works, see CydSensorsSource.h).

#include <CydStation.h>
#include <CydSensorsSource.h>

CydSensorsSource source;

void setup() { CydStation::begin(source); }

void loop() { CydStation::loop(); }
