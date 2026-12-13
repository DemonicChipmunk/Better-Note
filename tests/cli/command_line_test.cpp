#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/cli/command_line.h"

namespace {

using bnote::CommandKind;
using bnote::parseCommandLine;

} // namespace

TEST(CommandLineTest, NoArgumentsRunsEditor) {
    EXPECT_EQ(parseCommandLine({}).kind, CommandKind::Run);
}

TEST(CommandLineTest, HelpFlagsRequestHelp) {
    EXPECT_EQ(parseCommandLine({"-h"}).kind, CommandKind::Help);
    EXPECT_EQ(parseCommandLine({"--help"}).kind, CommandKind::Help);
}

TEST(CommandLineTest, VersionFlagsRequestVersion) {
    EXPECT_EQ(parseCommandLine({"-v"}).kind, CommandKind::Version);
    EXPECT_EQ(parseCommandLine({"--version"}).kind, CommandKind::Version);
}

TEST(CommandLineTest, UnknownArgumentIsAnErrorNamingIt) {
    const auto command = parseCommandLine({"--bogus"});

    EXPECT_EQ(command.kind, CommandKind::Error);
    EXPECT_NE(command.message.find("--bogus"), std::string::npos);
}
