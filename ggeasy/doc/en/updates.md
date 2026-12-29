# Updates and About

## Checking for updates at startup

At startup GGEasy asks GitHub for the latest release of the program ([releases page](https://github.com/XRay3D/GERBER_X3/releases)) and compares its number with its own version. Pre-releases are ignored.

If a newer version is out, the **New version** window appears: “GGEasy … is out (you have …)” with the links **Release page** and **All releases** and the **Open page** button. The window does not block your work, and you can close it at any time.

- The program tells you about each release once. It will tell you again about the next one.
- If the check failed (no network, no answer from GitHub), the program shows nothing.
- The request to GitHub contains only the program name and the version number.
- There is no check when the program is started with [script commands on the command line](cli.md#script-commands) or runs without a screen.

The program does not download or install itself: get the new version from the release page.

![The New version window with the links and the Open page button](images/ggeasy-newversion.png)

## About
<!-- help-widget: AboutForm -->

**Help → About** opens a window with the version and build information:

- a warning that this is a beta version and the program is provided as is;
- the build: date, compiler, Git branch and commit, program version;
- a link to the project website;
- the **Updates** line — the result of the check, see below;
- the **Check for updates at startup** check box;
- the text of the GNU GPL v3 license.

The window checks for updates every time it opens. The **Updates** line shows:

| Text | Meaning |
|---|---|
| Updates: checking… | Waiting for an answer from GitHub |
| Updates: this is the latest version (…). | There is nothing newer |
| Updates: … is out. Download | There is a new version; the link leads to its page |
| Updates: could not check (…). Releases | The reason is in parentheses; the link leads to the page with all releases |

![The About window with the Updates line and the Check for updates at startup check box](images/ggeasy-about.png)

### Check for updates at startup
<!-- help-widget: AboutForm/chbxCheckUpdates -->

The check box turns the [check at startup](#checking-for-updates-at-startup) on and off. It is on by default. The change is saved at once; you do not need to click **OK!**. The check in the About window itself does not depend on this check box.

To test this feature itself, the request address can be replaced with the `GGEASY_UPDATE_URL` environment variable; ordinary users do not need it.
