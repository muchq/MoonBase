# Word Chains site

The iPhone app’s landing page at [wordchains.uk](https://wordchains.uk). The Worker serves the files in `public/` directly.

The App Store metadata URLs are [Privacy Policy](https://wordchains.uk/privacy) and [Support](https://wordchains.uk/support).

Connect `muchq/MoonBase` to the `wordchains` Worker in the [Cloudflare Workers Builds dashboard](https://developers.cloudflare.com/workers/ci-cd/builds/). Use `main` as the production branch and `domains/games/apps/wordchains_site` as the root directory. Leave the build command empty. Use `npx wrangler deploy` as the deploy command and `domains/games/apps/wordchains_site/*` as the build watch path. The first production deploy attaches the custom domain from `wrangler.toml`.

Pull request builds use `npx wrangler preview`. Wrangler requires the empty `[previews]` table in `wrangler.toml` for an assets-only preview. [Cloudflare Preview configuration](https://developers.cloudflare.com/workers/previews/configuration/#wrangler-configuration-file)

Production deploys apply `preview_urls = true` so Cloudflare can publish `workers.dev` links for pull requests. To enable links before that deploy, turn on **Preview** under **Domains → Worker URL** for the `wordchains` Worker. [Cloudflare Preview URLs](https://developers.cloudflare.com/workers/previews/custom-domains/#enable-workersdev-preview-urls)

Run `npx wrangler dev` from this directory to preview the site, or `npx wrangler deploy --dry-run` to check the deployment bundle.

The screenshots are iPhone 17 simulator captures from the [Word Chains 1.0.2 iOS UI tests](https://github.com/muchq/MoonBase/actions/runs/47105150619/artifacts/15720599304), resized for the web.
