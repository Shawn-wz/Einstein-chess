#include "save.h"

#include <fstream>
#include <iomanip>
#include <string>
#include <system_error>

namespace {

constexpr char SAVE_DIRECTORY[] = "save";
constexpr char SAVE_EXTENSION[] = ".txt";

// Build the path for a numbered file in the save directory.
std::filesystem::path savePathForNumber(int number) {
    return std::filesystem::path(SAVE_DIRECTORY) /
        ("save" + std::to_string(number) + SAVE_EXTENSION);
}

// Publish a complete text save.
// Write to temporaryFile first, and return false if writing or renaming fails.
bool writeSaveFile(const LocalGame& localGame,
                   const std::filesystem::path& temporaryFile,
                   const std::filesystem::path& savePath) {
    const GameState& game = localGame.state;
    std::ofstream output(temporaryFile);
    output << game.playerSide << ' ' << game.currentSide << ' ' << localGame.die << '\n';
    for (const auto& row : game.board) {
        for (int piece : row) {
            output << std::setw(3) << piece;
        }
        output << '\n';
    }
    output.close();

    std::error_code error;
    if (output) {
        std::filesystem::rename(temporaryFile, savePath, error);
    }
    const bool saved = output && !error;
    std::filesystem::remove(temporaryFile, error);
    return saved;
}

} // namespace

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if the save cannot be written.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame) {
    const std::filesystem::path saveDirectory = SAVE_DIRECTORY;
    std::error_code error;
    std::filesystem::create_directory(saveDirectory, error);
    if (error) {
        return std::nullopt;
    }

    for (int number = 1; ; ++number) {
        const auto savePath = savePathForNumber(number);
        const auto filename = savePath.filename();
        if (std::filesystem::exists(savePath, error)) {
            continue;
        }
        if (error) {
            return std::nullopt;
        }

        // Reserve this number while writing so two instances do not share it.
        const auto temporaryDirectory = saveDirectory / (filename.string() + ".tmp");
        if (!std::filesystem::create_directory(temporaryDirectory, error)) {
            if (error) {
                return std::nullopt;
            }
            continue;
        }

        // Another instance may have finished this slot before we reserved it.
        const bool occupied = std::filesystem::exists(savePath, error);
        const bool saved = !error && !occupied &&
            writeSaveFile(localGame, temporaryDirectory / filename, savePath);
        std::filesystem::remove(temporaryDirectory, error);

        if (saved) {
            return savePath;
        }
        if (!occupied) {
            return std::nullopt;
        }
    }
}
