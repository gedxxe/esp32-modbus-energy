// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace fort {

// ArduinoJson 7 treats any `const char[N]` argument as a string literal: it
// stores the pointer instead of copying the characters. A char array member of
// a const object (a copied view, a const reference, a local snapshot) is such an
// argument. When that object is gone before serializeJson() runs, the response
// contains whatever memory now occupies that address. The 4.2.0-rc.5 field
// station returned raw control bytes this way, which made the dashboard JSON
// invalid. Passing the text as `const char*` makes ArduinoJson copy it.
inline const char *jsonText(const char *text) { return text ? text : ""; }

}  // namespace fort
