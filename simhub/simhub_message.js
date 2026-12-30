// SimHub > Custom serial devices > Update messages > Edit > "Use JavaScript"
// Paste this whole thing. Sends one line per update to the dash.

function n(v) { v = Number(v); return isFinite(v) ? v : 0; }

// Lap times can arrive as a TimeSpan string ("00:01:23.4560000"),
// seconds, or an object. Convert all of them to milliseconds.
function ms(v) {
  if (v === null || v === undefined) return 0;
  if (typeof v === 'number') return Math.round(v * 1000);
  if (typeof v === 'object' && v.TotalMilliseconds !== undefined) return Math.round(v.TotalMilliseconds);
  var parts = String(v).split(':');
  var sec = 0;
  for (var i = 0; i < parts.length; i++) sec = sec * 60 + n(parts[i]);
  return Math.round(sec * 1000);
}

var gear = $prop('Gear');
if (gear === null || gear === undefined || gear === '') gear = 'N';

var fields = [
  n($prop('SpeedKmh')).toFixed(0),
  String(gear),
  n($prop('Rpms')).toFixed(0),
  n($prop('MaxRpm')).toFixed(0),
  n($prop('Throttle')).toFixed(0),
  n($prop('Brake')).toFixed(0),
  n($prop('Fuel')).toFixed(1),
  ms($prop('CurrentLapTime')),
  ms($prop('LastLapTime')),
  ms($prop('BestLapTime')),
  n($prop('PersistantTrackerPlugin.SessionBestLiveDeltaSeconds')).toFixed(3),
  n($prop('Position')).toFixed(0),
  n($prop('CurrentLap')).toFixed(0),
  n($prop('WaterTemperature')).toFixed(0),
  n($prop('TCLevel')).toFixed(0),
  n($prop('ABSLevel')).toFixed(0),
  $prop('PitLimiterOn') ? 1 : 0
];

return '$' + fields.join(',') + '\n';
