# Connecting at home and in a gym

[Remote14](../README.md) · [Operation](operation.md) · [Recovery](synchronization.md)

## Configure Wi-Fi on the touchscreen

1. Open **Settings** on Remote14. Keep Offline immediately available on a
   fresh device. Never interrupt scoring to ask for network settings.
2. **Settings → Wi-Fi settings** opens **Saved** without a new scan when profiles exist. A check
   marks the connected network. Tap **+ Add network** to scan nearby 2.4 GHz
   networks. With no saved profiles the scan starts on entry. Tap **Manual**
   to enter an absent or hidden SSID and select security and visibility.
   **Back** from Nearby returns to Saved when profiles exist.
3. Enter the password on the handheld. Mask it and suppress touch traces
   during entry. Require explicit approval for open networks. Choose
   **Remember** or **Use once**. Clear draft credentials on cancellation or
   two minutes of inactivity.
4. Show progress and the result on Remote14. If a hotspot is still starting,
   turn it on and tap **Retry** without retyping the password. Keep the
   candidate in RAM until it receives an IP address.
   A failed replacement must leave the saved profile intact.

A phone is optional. To use one as a hotspot, enable 2.4 GHz compatibility
and select it on Remote14. Setup requires no companion device.

## Network profiles

Keep up to 16 saved profiles. **Saved** shows automatic networks in connection
order, starting at 1. Manual networks appear last without numbers. Open
**Preferences** to move a network up or down, toggle Auto-connect or change
visibility (**Visible** or **Hidden**). New and re-enabled automatic profiles
start at the end of the numbered list. Saving shifts the other positions
without interrupting the connection.

Store saved credentials in encrypted NVS. **Use once** keeps
credentials in RAM only, including the Wi-Fi driver
configuration. **Forget** clears saved credentials. Allow manual network
selection, signal inspection and deletion from the device.

On ESP32-C6 the settings partition uses HMAC-backed NVS with a protected
device key in eFuse KEY4. Provision it separately. Keep Offline and temporary
joins available without provisioning. See the [firmware guide](../firmware/README.md)
for compatibility and the development board trust boundary.

A typical order is home, a known venue, the operator's phone, then a borrowed
hotspot. Saving an open network leaves it manual. For unattended joins,
explicitly select **Auto-connect to open Wi-Fi → On** and save. Treat older
open profiles as manual until the owner opts in. Never downgrade a protected profile to an open one.

## Start automatic selection

Show Offline first, then load profiles in a worker. If any saved profile
allows Auto-connect, start **Auto** in the background on every boot.
Otherwise leave the radio off. Never open Settings automatically.
**Back** leaves Auto running during scoring. **Off** disconnects after any
pending attempt and stops Auto until the next boot or a tap on **Auto**.
A manual join, including **Use once**, takes over from Auto for this session.

## Decide whether a network works

- Try eligible visible profiles in list order. Probe configured hidden networks
  separately. Check association, IP acquisition and a known Dash14 response
  over verified HTTPS. A successful Wi-Fi association alone proves little.
- Before pairing, mark a network usable when the verified API returns the
  expected response. Try the next approved profile when the probe fails.
  Keep TLS verification enabled and redirects disabled. Portal detection is
  tracked separately in [#52](https://github.com/smith3v/remote14/issues/52).
- After pairing, a reachable server rejecting the device requires operator
  action. Switching SSIDs cannot restore revoked authorization.
- Retry the current link twice, try each alternative once per pass, then
  back off. Initial budgets are eight seconds for connection, three seconds
  for the API probe and 30 seconds between scans while disconnected. Tune on hardware.
  Stay on a healthy link during play, even if a preferred SSID reappears.
- Keep the coordinator running during scans. Test with BLE active and limit
  scanning if it delays board input. Show pending changes throughout failover.

### Development build

Set `DASH14_ORIGIN` to an HTTPS origin when building the C6 firmware.
During Auto, the station worker checks `GET /api/v1/control/game` after
obtaining IPv4. Before pairing, Dash14's JSON `401 invalid_credentials`
confirms that the API is reachable. The request has no token. The client
validates the certificate and hostname and keeps redirects disabled.
On a cold boot, the worker tries to set the clock via SNTP before TLS.

The development probe runs after each automatic join. Redirects, unexpected
responses, invalid certificates and failed connections cause Auto to try
the next approved profile.
Without the build option, Auto uses the IPv4 result. Server setup and
credential-aware checks belong to the pairing task.

## Pair with a Dash14 instance

Open **Settings → Dash14 pairing → Set up pairing** on Remote14. Choose
**Production** for `https://overlay.heren11.nl`, **Test** for
`https://dash14-dev.smith3v.com` or **Custom address** to enter an HTTPS
origin. Enter the device name. Verify both on the confirmation screen and
tap **Request code**. Send the displayed `/pair CODE` command with the five-digit code to the
instance's bot in a private admin chat within five minutes. Tap **Check
approval** on the handheld. The handheld redeems approval with a private
secret and saves the origin, name and credential in encrypted NVS.
**Pair again** replaces the stored pairing after successful approval.
Auto checks the saved server after Wi-Fi association.

Bind credentials and queued operations to the original instance. Changing
servers requires fresh pairing. Resolve outstanding work before switching,
and never send it to the new host. Forgetting a Wi-Fi profile leaves server
pairing intact. Disconnecting from a match leaves the device paired.
To remove a pairing, open **Settings → Dash14 pairing**. The screen shows
the command **/unpair ID** for the paired bot. If it cannot look up the ID,
use **/devices** in the bot to find it.

Choose **Unpair device → Unpair** to send the same revocation from the
handheld. Dash14 revokes the paired credential, releases any active control
and sends a private notice to the device owner. The handheld clears its
local credential once the server confirms the revocation or reports that
the credential is already invalid. If the device is offline, retry once
Wi-Fi is available.

The firmware uses public certificate authorities and waits for SNTP on a
cold boot. Test a fresh device with no clock, an expired certificate and a
wrong host. Private certificate authorities need a separate trust setup.

## Future BLE pairing

When Score14 integration begins, start pairing from Remote14 Settings.
Select the nearby board, confirm its identity and show the result on the
touchscreen. Allow cancellation there. BLE pairing is independent of Wi-Fi
profiles and Dash14 authorization. The BLE protocol remains deferred.
