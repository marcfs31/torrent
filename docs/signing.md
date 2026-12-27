# Sign the macOS downloads

This guide is for the owner of the repository. Once the five secrets below exist, each build of
`main` and of a version tag signs the disk images and the command line archives, and has Apple check
them (Apple calls this notarization). macOS then opens them without calling the developer unknown.
Until then the builds work the same, but the downloads are not signed.

| Secret | What it holds |
| --- | --- |
| `MACOS_CERTIFICATE` | The Developer ID Application certificate with its key, as Base64 text |
| `MACOS_CERTIFICATE_PASSWORD` | The password that you chose when you exported the certificate |
| `APPLE_API_KEY` | The whole text of the `.p8` key file, with its first and last line |
| `APPLE_API_KEY_ID` | The ID of that key |
| `APPLE_API_ISSUER_ID` | The issuer ID above the list of keys |

You add them under
[Settings > Secrets and variables > Actions](https://github.com/marcfs31/torrent/settings/secrets/actions)
with New repository secret. Do not put any of these in the repository, an issue or a chat.

## 1. Check the membership

Open [your Apple developer account](https://developer.apple.com/account) and go to Membership
details. The membership has to be active. The name there is the one that macOS shows for the app.

## 2. Create the certificate

You need the Mac on which you do this for step 3 as well, because the key of the certificate stays on it.

1. Open Keychain Access. In its menu, choose Certificate Assistant > Request a Certificate From a
   Certificate Authority.
2. Enter your email address and name, leave the CA email empty, choose Saved to disk, and save the
   file.
3. Open [Certificates](https://developer.apple.com/account/resources/certificates/list) and click
   the add button (+).
4. Under Software, choose Developer ID Application. Do not choose Developer ID Installer.
5. If it asks for an intermediary, choose G2 Sub-CA. The older one
   [expires on February 1, 2027](https://developer.apple.com/help/account/certificates/replace-developer-id-certificates).
6. Upload the file from step 2, download the certificate, and open it to add it to the login keychain.

## 3. Export it and add it to GitHub

1. In Keychain Access, choose the login keychain and My Certificates. Find Developer ID Application
   with your name. An arrow next to it shows that the key is there.
2. Right-click it, choose Export, and save it as `certificate.p12` on the desktop with a new, strong
   password. Add that password as `MACOS_CERTIFICATE_PASSWORD`.
3. In a terminal, copy the file as text, then paste it as `MACOS_CERTIFICATE`:

   ```sh
   base64 -i ~/Desktop/certificate.p12 | pbcopy
   ```

4. Keep the `.p12` file and its password in a password manager, and delete it from the desktop.

## 4. Create the key for Apple's check

1. Open [App Store Connect](https://appstoreconnect.apple.com/access/integrations/api), under Users
   and Access > Integrations > App Store Connect API. The first time, it may ask you to request access.
2. On the Team Keys tab, generate a key with the Developer role. Individual keys
   [do not work for this](https://developer.apple.com/documentation/appstoreconnectapi/creating-api-keys-for-app-store-connect-api).
3. Add its key ID as `APPLE_API_KEY_ID`, and the issuer ID above the list as `APPLE_API_ISSUER_ID`.
4. Download the key. Apple offers this only once. Copy its text, then paste it as `APPLE_API_KEY`:

   ```sh
   pbcopy < ~/Downloads/AuthKey_*.p8
   ```

5. Keep the `.p8` file in a password manager, and delete it from the downloads.

## If something goes wrong

- The build says that the certificate is not valid: export it again from My Certificates, where the
  key comes with it.
- Apple does not accept a file: the step "Have Apple check the macOS packages" prints Apple's reasons.
- The certificate or a key got out: revoke it on the page where you made it, and add a new one.
