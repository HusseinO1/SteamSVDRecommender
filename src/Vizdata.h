#pragma once
#include <string>
#include <vector>

struct VizNode {
    enum Kind : unsigned char {
        Candidate,
        Played,
        Recommended
    };

    int appId = 0;
    std::string name;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Kind kind = Candidate;

    double weight = 0.0;
    double score = 0.0;
    int rank = 0;
    std::string tags;
};

struct VizLink {
    int from = -1;
    int to = -1;
    std::string sharedTag;
    double strength = 0.0;
};

struct VizData {
    std::vector<VizNode> nodes;
    std::vector<VizLink> links;
    bool empty() const { return nodes.empty(); }
};