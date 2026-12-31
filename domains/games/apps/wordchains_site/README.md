# Word Chains site

The iPhone app’s landing page at [wordchains.uk](https://wordchains.uk). The Worker serves the files in `public/` directly.

[/play](https://wordchains.uk/play/) is the iOS app's single-player game for the browser: Quick Play, the Daily Challenge, and Time Attack, with the same screens, scoring, and sounds. Races stay in the app. `public/play/game.js` ports the rules from `wordchains_ios/Sources/Models`; `app.js` draws the screens. Every client deals the same puzzle for a given local date and difficulty, regardless of time zone. `test/daily_vectors.tsv` pins this for the web, iOS, and [Android](../../libs/wordchains_kt/README.md); `test/daily_puzzles.tsv` and `test/daily_fallbacks.tsv` pin the shipped word lists' puzzles and the fallback draw for the web and Android. Stats and settings live in `localStorage`.

The Worker serves `public/` without a build, so `public/play` carries copies of its word lists: `words.txt` is `//domains/games/libs/wordchain_race:race_words`, `common_words.txt` and `SCOWL_COPYRIGHT.txt` copy `common_words.txt` and `SCOWL_COPYRIGHT` from the same package. `definitions.json` and `WORDNET_LICENSE.txt` copy `//domains/games/apps/wordchains_ios:definitions.json` and its `WORDNET_LICENSE`. `bazel test :word_lists_test` fails when a copy drifts from its source. The [Android app](../wordchains_android) builds in the first three.

Run the tests from `test/` with `npm ci`, then `npm test` for the rules and `npm run test:browser` for the pages in Chromium at phone and desktop sizes. CI runs both in the `test-wordchains-web` job.

The App Store metadata URLs are [Privacy Policy](https://wordchains.uk/privacy) and [Support](https://wordchains.uk/support).

Connect `muchq/MoonBase` to the `wordchains` Worker in the [Cloudflare Workers Builds dashboard](https://developers.cloudflare.com/workers/ci-cd/builds/). Use `main` as the production branch and `domains/games/apps/wordchains_site` as the root directory. Leave the build command empty. Use `npx wrangler deploy` as the deploy command and `domains/games/apps/wordchains_site/*` as the build watch path. The first production deploy attaches the custom domain from `wrangler.toml`.

Pull request builds use `npx wrangler preview`. Wrangler requires the empty `[previews]` table in `wrangler.toml` for an assets-only preview. [Cloudflare Preview configuration](https://developers.cloudflare.com/workers/previews/configuration/#wrangler-configuration-file)

Production deploys apply `preview_urls = true` so Cloudflare can publish `workers.dev` links for pull requests. To enable links before that deploy, turn on **Preview** under **Domains → Worker URL** for the `wordchains` Worker. [Cloudflare Preview URLs](https://developers.cloudflare.com/workers/previews/custom-domains/#enable-workersdev-preview-urls)

Run `npx wrangler dev` from this directory to preview the site, or `npx wrangler deploy --dry-run` to check the deployment bundle.

The screenshots are iPhone 17 simulator captures from the [Word Chains 1.0.2 iOS UI tests](https://github.com/muchq/MoonBase/actions/runs/47105150619/artifacts/15720599304), resized for the web.
