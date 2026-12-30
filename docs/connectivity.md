# Connecting at home and in a gym

[Remote14](../README.md) · [Operation](operation.md) · [Recovery](synchronization.md)

## Configure without an app

1. Offer setup on first use when no profiles exist. Keep Offline immediately
   available. Later, start setup explicitly from Settings. An outage during a
   match must never open the configuration network.
2. Start a temporary password-protected SoftAP with a unique device suffix
   and a fresh random password. Show a Wi-Fi QR code on the remote. Join from
   a phone or laptop. Assign `192.168.14.14` to the SoftAP interface.
   Offer a captive setup page and show `http://192.168.14.14` on screen
   for manual access.
3. Serve configuration only on the setup interface. Require an active setup
   session for changes. Never return stored passwords or tokens to the page.
   Scan for 2.4 GHz networks or accept a manually entered SSID and security
   type. Support hidden and currently absent hotspots.
4. Enter a device name and an HTTPS server URL such as
   `https://scores.example.org`. Keep both configurable in the same firmware
   image. Close setup on completion or after five idle minutes. Report
   connection results on the remote, since the browser may have disconnected.

**One phone, two roles.** If the setup phone will supply the hotspot, enter
its name and password manually, save, leave setup and enable the hotspot.
Use a 2.4 GHz compatible setting. The remote should retry while the hotspot
starts. No second phone or app is needed.

## Network profiles

Target up to 16 saved profiles with SSID, security mode, hidden flag,
priority and auto-connect preference. Store saved credentials in encrypted
NVS. **Use once** keeps credentials in RAM only, including the Wi-Fi driver
configuration. **Forget** clears saved credentials. Allow manual network
selection, signal inspection and deletion from the device.

On ESP32-C6 the settings partition uses HMAC-backed NVS with a protected
device key in eFuse KEY4. Provision it separately. Keep Offline and temporary
joins available without provisioning. See the [firmware guide](../firmware/README.md)
for compatibility and the development board trust boundary.

A typical order is home, a known venue, the operator's phone, then a borrowed
hotspot. Join an open network only after explicit selection or prior approval
for automatic use. Never downgrade a protected profile to an open one.

## Decide whether a network works

- Try eligible visible profiles by priority. Probe configured hidden networks
  separately. Check association, IP acquisition and a known Dash14 response
  over verified HTTPS. A successful Wi-Fi association alone proves little.
- A venue login page or redirect means **Login required**. Skip that network
  and offer the phone hotspot. Automating third-party portals is out of scope.
- Distinguish invalid credentials, certificate failures and server outages
  from Wi-Fi failure. Never disable certificate checks or forward credentials
  across redirects. A reachable server rejecting a device requires operator
  action. Switching SSIDs cannot fix revoked authorization.
- Retry the current link twice, try each alternative once per pass, then
  back off. Initial budgets are eight seconds for connection, three seconds
  for the API probe and 30 seconds between scans while disconnected. Tune on hardware.
  Stay on a healthy link during play, even if a preferred SSID reappears.
- Keep the coordinator running during scans. Test with BLE active and limit
  scanning if it delays board input. Show pending changes throughout failover.

## Pair with a Dash14 instance

Choose **Pair device**. Show the server identity, device name and short-lived
code. An admin approves it through the instance's Telegram bot. Only the
initiating device can redeem the approval using a separate private secret.
Store the resulting revocable credential in encrypted storage.

Bind credentials and queued operations to the original instance. Changing
servers requires fresh pairing. Resolve outstanding work before switching,
and never send it to the new host. Forgetting a Wi-Fi profile leaves server
pairing intact. Disconnecting from a match leaves the device paired.
Revocation removes future control rights.

The final provisioning library, trust setup for private certificate
authorities and time synchronization at cold boot remain open. Test a
fresh device with no clock, an expired certificate and a wrong host.
