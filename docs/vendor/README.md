The firmware updater uses local copies of the published browser bundles.
It loads its dependencies from this site and handles firmware files locally.

- [esptool-js 0.7.1](https://www.npmjs.com/package/esptool-js/v/0.7.1), Apache-2.0. The file published as `bundle.js` is named `bundle.mjs` here for ES module loading.
- [js-md5 0.8.3](https://www.npmjs.com/package/js-md5/v/0.8.3), MIT. esptool-js uses it for the flash write checksum.

The binaries for individual devices are kept outside the website.
