# Sign-in and tokens

How OmaTeams gets and keeps access to a work or school account: the browser sign-in through a helper program, token refresh per resource, the keychain, silent renewal when the 24-hour session dies, what the window shows when a session ends, and what sign-out deletes. The app itself loads no browser engine (`web-signin-helper`).

## Files

- `native/src/oauth.h`, `oauth.cpp`: `OAuth`, the sign-in flows, access tokens per resource, silent renewal; `TokenStore`, `KeychainTokenStore` (in `oauth.cpp`) and `MigratingTokenStore`.
- `native/src/websignin.h`, `websignin.cpp`: `WebSignIn`, the authorization-code-with-PKCE request of Teams on the web and the reading of its answer; the constants in `websignin::`.
- `native/src/signinhelper.h`, `signinhelper.cpp`: `SignInHelper`, which runs `omateams-signin` as a process; also forgets and migrates its web profile.
- `native/signin/main.cpp`, `native/signin/SignIn.qml`: the `omateams-signin` program: Microsoft's sign-in page in QtWebEngine.
- `native/src/backend.cpp`: `startLogin`, `cancelLogin`, `onAuthFailed`, `logout`, and the `OAuth` signal wiring in the constructor.
- `native/qml/Main.qml` (`sessionBanner`), `native/qml/LoginPage.qml`: what the window shows; `native/qml/ConversationsPage.qml`: the Sign out entry.

## Signing in

`Backend::startLogin()` calls `OAuth::startWebLogin()`; with `OMATEAMS_SIGNIN=device` it calls `startDeviceLogin()` instead, the OAuth device code flow, which tenants can block by policy and which is the only flow with a code to show (`LoginPage.qml`). The device flow uses purple-teams' client id (`kClientId` in `oauth.cpp`).

The browser sign-in is Teams on the web's own: the authorization code flow with PKCE, as a single-page app (`websignin::kClientId`, redirect `https://teams.cloud.microsoft/v2/authv2`, scope `https://api.spaces.skype.com/.default openid profile offline_access`). `WebSignIn::create()` makes a random verifier and state and the authorize URL under `https://login.microsoftonline.com/organizations` (`response_mode=fragment`, `S256` challenge, `prompt=select_account`, or `prompt=none` when silent). `OAuth::runHelper()` hands that URL to `SignInHelper::run()`.

`SignInHelper` starts `omateams-signin --url <page> --redirect <return address> [--silent]`, found next to the app or in `PATH` (`helperPath`). A silent run sets `QT_QPA_PLATFORM=offscreen`, so no window shows. The helper's `SignIn.qml` shows the page in a `WebEngineView`; when navigation is about to reach the return address it ignores the request, so the real Teams page never loads, and `Bridge::finished()` prints the address on one line of stdout and exits 0. Exit codes: 2 the window was closed, 3 a silent run got no answer within 30 seconds, 64 bad arguments, 1 anything else. `SignInHelper` reads the last line that is the return address; cancelling terminates the process. Only one run at a time; a second `run()` fails at once. The helper's web profile (`storageName "session"`, persistent cookies) keeps the Microsoft session, under the application name `omateams-signin`, apart from the app's own data.

`WebSignIn::answerFrom()` reads the code from the fragment (the query is accepted too), checks `state`, and reports Microsoft's `error` with its first description line; `login_required`, `interaction_required`, `consent_required` and `account_selection_required` set `loginRequired`. `OAuth::redeemWebCode()` then posts the code to `/oauth2/v2.0/token` with `Origin: https://teams.cloud.microsoft` (Microsoft redeems a single-page app's codes and refresh tokens only from the Teams origin; `postForm(..., spa=true)`). The first access token, for the Teams middle tier, is kept in the cache; the refresh token is stored; `signedIn()` makes `Backend::connectChat` run. Closing the window without signing in emits `webLoginCancelled`, which returns the state to `SignedOut`.

## Tokens per resource

`OAuth::accessToken(resource, cb)` serves a cached token while it has more than 120 seconds left (`kExpirySlackSecs`); otherwise it posts a `refresh_token` grant for scope `<resource>/.default openid profile offline_access`. Several callers asking for one resource at once share one request (`m_pending`). A new refresh token in the answer replaces the stored one (`storeRefreshToken`). Backend asks for these resources: `https://api.spaces.skype.com` (the sign-in resource: the skype token exchange, profiles, calendar, people search, pictures, Trouter), `https://chatsvcagg.teams.microsoft.com` (the chats and teams summary), `https://presence.teams.microsoft.com` (presence) and `https://graph.microsoft.com` (files, new meetings, calendar replies). On a failure `failed(message, sessionLost)` is emitted and the callback is not called; `sessionLost` is true for `invalid_grant` and `interaction_required`.

A refresh token is stored as the bare token (device flow) or as `web1|<sign-in time, epoch seconds>|<token>` (browser sign-in, which `useStoredToken` reads back, so a restart knows how old the session is). `isWebSession()` and `webSignedInAt()` expose it. The browser's client id and `Origin` header are used for every refresh while `m_web` is set.

## The keychain

`TokenStore` is the interface (`read`, `write`, `remove`), so tests use a store in memory (`setTokenStore`) and never the system keychain. The real one, `KeychainTokenStore`, uses QtKeychain (KWallet or Secret Service) under service `omateams` and key `refresh_token` (`OAuth::keychainService()`). The `OAuth` constructor wraps it in a `MigratingTokenStore`: when the current service has no token it reads the legacy services `kollega` and `ac-teams-native` (`legacyKeychainServices()`, newest first), copies the first token found into `omateams`, and removes the old entry only after the write succeeded; writes and removals go to the current store only (`keep-session-across-rename`). `SignInHelper::takeOverLegacySession()` does the same for the helper's web profile folder (`kollega-signin` to `omateams-signin`), called from `main()` before anything can start the helper, and never over an existing new folder. A failed keychain write is reported as "Cannot save the session in the keychain".

## Silent renewal

A browser sign-in's refresh token lasts 24 hours from the sign-in. `OAuth::renewWebSessionIfDue()` runs a silent sign-in (`runHelper(true)`, `prompt=none`, from the helper's saved Microsoft session) when the session is older than `kWebRenewAfterSecs` (12 hours). It runs once when the stored session is loaded (`Backend` calls it after `ready(true)`) and every 30 minutes (`m_renewTimer`, started for browser sessions). A device-code session is not renewed this way.

When a refresh fails with `invalid_grant` or `interaction_required` on a browser session, the request does not fail at once: it is parked in `m_waitingForRenewal` and one silent sign-in is tried first (`silent-renewal-before-login`); every parked request carries on with the new session when it succeeds. Two guards avoid loops: a request refused with a token that has since been replaced is simply asked again with the new one, and a session that dies within 120 seconds of a silent renewal (`kRenewGuardSecs`) is not renewed again. A silent run stays busy until its code is redeemed, so a request that fails in between waits for it.

## Session end and the banner

When the silent sign-in does not work (or a refresh fails on a device-code session), `OAuth::signOut()` runs and `failed(message, true)` is emitted. `Backend::onAuthFailed()` then calls `stopSession()` (timers, Trouter and chat tokens stop) and, if there was a session (`Starting`, `Connecting` or `Connected`), sets `m_sessionEnded` and the state `SignedOut`. `Connection::showLoginPage()` keeps the chat list instead of the login page in that case, and `Main.qml`'s `sessionBanner` shows "Your session has ended. The chats below are from before; sign in again to get new messages." with a "Sign in again" button (`start-from-cache`). The button calls `startLogin()`; while the helper's window is open the banner says so and offers "Cancel". A failure that is not a lost session (no network, say) while `Connecting` becomes a scheduled reconnect, not a session end (`context/connection.md`). With no session at start-up the state is `SignedOut` and `LoginPage.qml` shows.

## Sign-out

"Sign out" in the menu of the chat list (`ConversationsPage.qml`) calls `Backend::logout()`: `OAuth::signOut()` (cancels any sign-in, clears the cache and the keychain entry), `SignInHelper::forgetSession()` (removes `omateams-signin` under the data and cache folders, so the Microsoft session goes too), the `state/` cache folder is removed, the message database is destroyed and recreated empty, and the in-memory models, people and presence are cleared (`resetChatState`). The state becomes `SignedOut` and the login page shows.

## Known gaps

- `KeychainTokenStore` is not covered by any test (the tests use an in-memory store and never the system keychain), and neither is the `omateams-signin` program or `SignInHelper::run()`'s process handling: `tst_oauth` replaces the helper with `setHelperRunner`, and `tst_signinhelper` covers only the move of the legacy web profile.
- Sign-out does not delete `~/.cache/omateams/omateams/avatars/` or `media/` (only the in-memory maps are cleared), nor the QSettings file.
