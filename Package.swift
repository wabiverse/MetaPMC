// swift-tools-version: 5.10
import PackageDescription

// a library that exports nothing can not be a dll, so windows links it into whatever uses it
#if os(Windows)
  let libraryType: Product.Library.LibraryType? = nil
#else
  let libraryType: Product.Library.LibraryType? = .dynamic
#endif

let package = Package(
  name: "MetaPMC",
  platforms: [
    .macOS(.v14),
    .visionOS(.v1),
    .iOS(.v17),
    .tvOS(.v17),
    .watchOS(.v10),
  ],
  products: [
    .library(
      name: "PMC",
      type: libraryType,
      targets: ["PMC"]
    ),
  ],
  targets: [
    .target(
      name: "PMC",
      publicHeadersPath: "lib/public",
      cxxSettings: [
        .headerSearchPath("."),
        .define("_POSIX_C_SOURCE", to: "200809L", .when(platforms: [.linux, .android])),
        .define("_USE_MATH_DEFINES", .when(platforms: [.windows])),
        .define("_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH", .when(platforms: [.windows])),
        .define("_ALLOW_KEYWORD_MACROS", to: "1", .when(platforms: [.windows])),
        .define("static_assert(_conditional, ...)", to: "", .when(platforms: [.windows])),
      ]
    ),
  ],
  cLanguageStandard: .gnu17,
  cxxLanguageStandard: .cxx20
)
