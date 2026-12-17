// Runs the settings page's own firmware check (firmwareTag() in ui/index.html) on a freshly built
// firmware.bin, so a build whose Setup > Firmware page would refuse its own firmware fails CI.
// 1.0.0 to 1.4.0 shipped with a page that refused every file (it searched for the old tag's "D").
//
//   node .github/workflows/check_page_tag.js ui/index.html .pio/build/<env>/firmware.bin <version>
const fs = require("fs");

const [page, bin, version] = process.argv.slice(2);
const src = fs.readFileSync(page, "utf8");
const m = src.match(/function firmwareTag\(bytes\) \{[\s\S]*?\n\}\n/);
if (!m) {
  console.log("::error::firmwareTag() not found in " + page);
  process.exit(1);
}
const firmwareTag = new Function("return (" + m[0] + ")")();
const tag = firmwareTag(new Uint8Array(fs.readFileSync(bin)));
if (!tag) {
  console.log("::error title=Setup page would refuse this firmware::firmwareTag() in " + page +
              " found no PDFW1 tag in " + bin + ", so Wi-Fi updates to this build would be refused.");
  process.exit(1);
}
if (version && tag.version !== version) {
  console.log("::error::The page read version " + tag.version + " from " + bin + ", expected " + version);
  process.exit(1);
}
console.log("Setup page accepts " + bin + ": board " + tag.board + ", version " + tag.version);
