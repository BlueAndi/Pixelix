/* Load the local copy of the Bootstrap JS bundle, if the CDN was not reachable,
 * e.g. in a network without internet access.
 *
 * Include it as a classic script directly after the CDN script. A script
 * element whose request failed is never executed again with another source,
 * therefore the local copy is written as a new script element. The parser
 * executes it before the following scripts, so their order is kept and they
 * can use bootstrap as before.
 */
if ("undefined" === typeof bootstrap) {
    document.write('<script src="/js/bootstrap.bundle.min.js"></script>');
}
