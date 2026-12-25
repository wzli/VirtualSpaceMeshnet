#pragma once
#include <vsm/msg_types_generated.h>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <iostream>
#include <unordered_map>

namespace vsm {

class Graphviz {
public:
    struct Node {
        NodeInfoT info;
        std::vector<std::string> peers;
        bool initialized = false;
    };

    bool receivePeerUpdates(const Message* msg) {
        if (!msg || !msg->peers() || !msg->source() || !msg->source()->address() ||
                !msg->source()->coordinates() || msg->source()->coordinates()->size() < 2) {
            return false;
        }
        auto& node = _nodes[msg->source()->address()->c_str()];
        if (node.initialized && msg->source()->sequence() <= node.info.sequence) {
            return false;
        }
        msg->source()->UnPackTo(&(node.info));
        node.initialized = true;
        node.peers.clear();
        for (auto peer : *msg->peers()) {
            if (peer && peer->address() && peer->coordinates() &&
                    peer->coordinates()->size() >= 2) {
                node.peers.emplace_back(peer->address()->c_str());
                auto& peer_node = _nodes[node.peers.back()];
                if (!peer_node.initialized || peer->sequence() > peer_node.info.sequence) {
                    peer->UnPackTo(&(peer_node.info));
                    peer_node.initialized = true;
                }
            }
        }
        return true;
    };

    int saveGraph(const std::string& file_name, const std::string& ignore_address = "") const {
        std::ofstream file;
        file.open(file_name);
        if (file.fail()) {
            int err = errno;
            std::cout << std::strerror(err) << " - Error saving graph\r\n";
            return err;
        }
        file << "digraph {\r\n  overlap = false;\r\n  spline = true;\r\n  node [shape=circle]\r\n";
        for (const auto& node : _nodes) {
            if (node.first == ignore_address) {
                continue;
            }
            const auto& coords = node.second.info.coordinates;
            file << "  \"" << node.first << "\" [";
            if (!node.second.info.name.empty()) {
                file << "label=\"" << node.second.info.name << "\" ";
            }
            if (coords.size() >= 2) {
                file << "pos=\"" << coords[0] << "," << coords[1] << "!\"";
            }
            file << "]\r\n";
            for (const auto& peer : node.second.peers) {
                if (peer != ignore_address && peer != node.first) {
                    file << "  \"" << node.first << "\" -> \"" << peer << "\"\r\n";
                }
            }
        }
        file << "}\r\n";
        file.close();
        return 0;
    }

private:
    std::unordered_map<std::string, Node> _nodes;
};

}  // namespace vsm
