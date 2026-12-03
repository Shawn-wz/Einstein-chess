#include <iostream>
#include <string>

#include "jsoncpp/json.h"

// Read the current Botzone request and write its layout response to stdout.
// Return 1 for malformed input or an unsupported phase.
int main() {
    std::string line;
    Json::Value input;
    Json::Reader reader;
    if (!std::getline(std::cin, line) || !reader.parse(line, input, false) ||
        !input.isObject()) {
        std::cerr << "Invalid Botzone input.\n";
        return 1;
    }

    // The current request is the one that has no matching response yet.
    const Json::Value& requests = input["requests"];
    const Json::Value& responses = input["responses"];
    if (!requests.isArray() || !responses.isArray() || requests.empty() ||
        responses.size() != requests.size() - 1) {
        std::cerr << "Invalid Botzone request history.\n";
        return 1;
    }

    const Json::Value& request = requests[responses.size()];
    if (request.isObject() && request["phase"] == "layout") {
        // Each number corresponds to the square at the same index in region.
        Json::Value layout(Json::arrayValue);
        for (int piece = 1; piece <= 6; ++piece) {
            layout.append(piece);
        }

        Json::Value output;
        output["response"]["layout"] = layout;
        std::cout << Json::FastWriter().write(output);
        return 0;
    }

    std::cerr << "Unsupported Botzone request phase.\n";
    return 1;
}
