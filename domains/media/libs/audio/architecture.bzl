"""Keeps a page about the code true to it."""

load("@rules_cc//cc:defs.bzl", "cc_test")

def architecture_test(name, data):
    """Checks that what docs/ARCHITECTURE.md names exists. See testing/page.h.

    Args:
      name: Of the test.
      data: The page, and everything it links to.
    """
    cc_test(
        name = name,
        size = "small",
        srcs = ["//domains/media/libs/audio/testing:page_checks.cc"],
        data = data,
        env = {"PAGE": native.package_name() + "/docs/ARCHITECTURE.md"},
        deps = [
            "//domains/media/libs/audio/testing:page",
            "@googletest//:gtest_main",
        ],
    )

def page_sources(name, deps = []):
    """Declares all that a page could link to in this package. Read, never compiled.

    Args:
      name: Of the filegroup.
      deps: The same from other packages.
    """
    native.filegroup(
        name = name,
        srcs = native.glob(
            [
                "*.bzl",
                "*.cc",
                "*.h",
                "*.md",
                "BUILD.bazel",
                "docs/*.md",
            ],
            allow_empty = True,
        ) + deps,
        visibility = ["//domains/media:__subpackages__"],
    )

def plugin_page(name):
    """Checks a plug-in's docs/ARCHITECTURE.md, which can name anything in its package or in libs/audio.

    Args:
      name: Of the plug-in.
    """
    page_sources(name = "sources")
    architecture_test(
        name = name + "_architecture_test",
        data = [
            ":sources",
            "//domains/media/libs/audio:sources",
        ],
    )
