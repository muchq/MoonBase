"""Builds plug-in bundles for macOS from any host."""

def _macos_impl(_settings, attr):
    return {
        "//command_line_option:macos_minimum_os": attr.minimum_os,
        "//command_line_option:platforms": str(attr.platform),
    }

_macos = transition(
    implementation = _macos_impl,
    inputs = [],
    outputs = [
        "//command_line_option:macos_minimum_os",
        "//command_line_option:platforms",
    ],
)

def _macos_bundles_impl(ctx):
    # The transition builds into a directory named by a hash. These links put
    # the bundles in bazel-bin, under the target's name.
    links = []
    for bundle in ctx.files.srcs:
        link = ctx.actions.declare_directory(ctx.label.name + "/" + bundle.basename)
        ctx.actions.symlink(output = link, target_file = bundle)
        links.append(link)
    return [DefaultInfo(files = depset(links))]

macos_bundles = rule(
    implementation = _macos_bundles_impl,
    attrs = {
        "minimum_os": attr.string(mandatory = True),
        "platform": attr.label(default = "@llvm//platforms:macos_aarch64"),
        "srcs": attr.label_list(cfg = _macos),
    },
)
