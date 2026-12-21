# Code signing

| Download | Signed |
|---|---|
| [Microsoft Store](https://apps.microsoft.com/detail/9NZVNDBJ7Q6W) | Yes, by Microsoft when it is published in the Store |
| Windows installer and portable version | No, a certificate costs money. Windows can show a SmartScreen warning: *More info* → *Run anyway* |
| macOS | No. Right-click the app → *Open* the first time |
| Linux | No |

If you want a signed version on Windows, use the Microsoft Store.

## Where the files come from

The files on the [releases page](https://github.com/stanotermans/vlcmediaplayerv2/releases) are built by [GitHub Actions](.github/workflows/qt.yml) from the source code in this repository, not on a personal computer. Only download Vela Player from there, from the [website](https://stanotermans.github.io/vlcmediaplayerv2/) or from the Microsoft Store.

GitHub shows a SHA-256 checksum next to every file of a release. To compare it with your download on Windows:

```powershell
Get-FileHash .\Vela-Player-Setup-<version>-x64.exe
```

## Privacy and reporting

What the app sends and when is in the [privacy policy](https://stanotermans.github.io/vlcmediaplayerv2/privacy.html). If you find a file that doesn't seem right, or have another security concern, follow the [security policy](SECURITY.md).
