# TippyCasts site

The [iPhone app](../podcasts_ios/README.md) has a static landing page and two
App Store metadata pages at [Support](https://tippycasts.uk/support) and
[Privacy Policy](https://tippycasts.uk/privacy). Until the listing is public,
the homepage says “Coming soon for iPhone”. Email links use hello@tippycasts.uk.

Run `npx wrangler dev` here to preview all three routes. Check the navigation at
phone and desktop widths and run `npx wrangler deploy --dry-run` to validate the
bundle. Cloudflare serves `public/` directly without a build step.

## Cloudflare setup

Connect the `tippycasts` Worker to `muchq/MoonBase` in
[Workers Builds](https://developers.cloudflare.com/workers/ci-cd/builds/).

| Setting | Value |
| --- | --- |
| Production branch | `main` |
| Root directory | `domains/media/apps/tippycasts_site` |
| Build watch path | `domains/media/apps/tippycasts_site/*` |
| Build command | Leave empty |
| Deploy command | `npx wrangler deploy` |
| Non-production branch command | `npx wrangler preview` |

The first production deployment attaches the custom domain in `wrangler.toml`.
Keep the empty `[previews]` table for asset-only previews. To get preview links
before the first deploy, enable **Preview** under **Domains → Worker URL**.
Set up email routing separately.

## Artwork

The icon comes from the iOS app. The moonlit cat illustration was generated for
this site. The three WebP screenshots come from the [TippyCasts 0.1.53 iPhone 17
simulator run](https://github.com/muchq/MoonBase/actions/runs/50994228796/artifacts/17522920744)
using captures 21 (library), 46 (music player) and 38 (sound).
