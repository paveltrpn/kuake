module;

#include <string>
#include <optional>

export module common : cmdopt;

namespace tire {

export struct CmdOpt final {
    CmdOpt() = delete;

    CmdOpt( int argc, char** argv ) {
        //
    }

    CmdOpt( const CmdOpt& ) = default;
    CmdOpt( CmdOpt&& ) = default;
    auto operator=( const CmdOpt& ) -> CmdOpt& = default;
    auto operator=( CmdOpt&& ) -> CmdOpt& = default;

    ~CmdOpt() = default;

    auto help() const -> void {
        //
    }

private:
    // Display help message (--help).
    bool _helpNeeded{};

    // Session wide user provided pak path (--pakpath "{path}").
    std::optional<std::string> _pakPath{};

    // Is client launch server process (--alone).
    bool _clAlone{};

    // Server runs alone, bside of client (--didicated).
    bool _svDidicated{};

    // String to execute (--exec "{some tokens; to execute;}").
    std::optional<std::string> _execString{};
};

}  // namespace tire
