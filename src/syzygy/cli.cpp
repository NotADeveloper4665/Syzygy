#include "cli.h"

#include <stdexcept>
#include <string_view>

namespace syzygy {
  cli_options parse_cli(int argc, char *argv[]) {
    cli_options options;
    std::string encoder;
    bool h264 = false;
    for (int i = 0; i < argc; ++i) {
      const std::string_view arg(argv[i]);
      if (i == 0) {
        options.arguments.emplace_back(arg);
      } else if (arg == "--help") {
        return {{argv[0], "--help"}, false, false};
      } else if (arg == "-status") {
        options.status = true;
      } else if (arg == "-stop") {
        options.stop = true;
      } else if (arg == "-foreground") {
        options.foreground = true;
      } else if (arg == "-s") {
        options.start = true;
      } else if (arg == "-quic") {
        options.quic = true;
      } else if (arg == "-tails") {
        options.tails = true;
      } else if (arg == "-psk") {
        options.print_key = true;
      } else if (arg == "-h264") {
        h264 = true;
      } else if (arg == "-headless") {
        options.headless = true;
      } else if (arg == "-virtual") {
        options.virtual_display = true;
      } else if (arg == "-auto") {
        options.automatic = true;
      } else if (arg == "-nvec" || arg == "-nvenc" || arg == "-vaapi" || arg == "-software") {
        const std::string selected = arg == "-nvec" || arg == "-nvenc" ? "nvenc" : std::string(arg.substr(1));
        if (!encoder.empty() && encoder != selected) {
          throw std::invalid_argument("Select only one encoder shortcut");
        }
        encoder = selected;
        options.encoder_override = true;
      } else if (arg.substr(0, 2) == "--") {
        // Apollo commands consume the rest of argv verbatim (including passwords).
        if (options.print_key || options.start || options.quic || options.status || options.stop || options.foreground || h264 || options.automatic || options.virtual_display || options.headless || options.tails || !encoder.empty()) {
          throw std::invalid_argument("Use Syzygy shortcuts separately from --commands");
        }
        for (; i < argc; ++i) {
          options.arguments.emplace_back(argv[i]);
        }
      } else {
        if (arg.substr(0, 8) == "encoder=") options.encoder_override = true;
        if (arg.substr(0, 8) == "capture=") options.capture_override = true;
        options.arguments.emplace_back(arg);
      }
    }
    if (options.status && options.stop) {
      throw std::invalid_argument("Use -status and -stop separately");
    }
    if (options.tails) options.arguments.emplace_back("tails_pairing=enabled");
    if (options.headless) {
      if (options.virtual_display) throw std::invalid_argument("Use -headless separately from -virtual");
      for (const auto &arg : options.arguments) {
        if (arg.compare(0, 8, "capture=") == 0 && arg != "capture=kwin") {
          throw std::invalid_argument("-headless requires its private KWin capture backend");
        }
      }
      options.capture_override = true;
      options.arguments.emplace_back("capture=kwin");
      options.arguments.emplace_back("portal_virtual_display=disabled");
    }
    if (options.virtual_display) {
      for (const auto &arg : options.arguments) {
        if (arg.compare(0, 8, "capture=") == 0 && arg != "capture=portal") {
          throw std::invalid_argument("-virtual requires capture=portal");
        }
      }
      options.capture_override = true;
      options.arguments.emplace_back("capture=portal");
      options.arguments.emplace_back("portal_virtual_display=enabled");
    }
    if (!encoder.empty()) {
      options.arguments.emplace_back("encoder=" + encoder);
    }
    if (h264) {
      options.arguments.emplace_back("hevc_mode=1");
      options.arguments.emplace_back("av1_mode=1");
    }
    return options;
  }
}
