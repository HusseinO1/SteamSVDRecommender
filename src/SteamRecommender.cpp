#include "SteamRecommender.h"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <utility>

namespace {
constexpr int kWallpaperEngineAppId = 431960;
}

SteamRecommender::SteamRecommender(QObject* parent) : QObject(parent) {}

std::string SteamRecommender::fetchUrl(const std::string& url) {
    QNetworkAccessManager localNetManager;
    QNetworkRequest request(QUrl(QString::fromStdString(url)));
    QNetworkReply* reply = localNetManager.get(request);

    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    std::string result;
    if (reply->error() == QNetworkReply::NoError) {
        result = reply->readAll().toStdString();
    }
    reply->deleteLater();
    return result;
}

bool SteamRecommender::loadCatalogFromJson(const std::string& jsonFilePath) {
    std::ifstream file(jsonFilePath);
    if (!file.is_open()) {
        emit errorOccurred("Could not open JSON file.");
        return false;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string jsonText = buffer.str();

    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonText));
    if (!doc.isObject()) {
        emit errorOccurred("Invalid JSON file format.");
        return false;
    }

    m_catalog.clear();
    QJsonObject root = doc.object();

    for (auto it = root.begin(); it != root.end(); ++it) {
        int appId = it.key().toInt();
        if (appId == kWallpaperEngineAppId) continue;

        GameData gd;
        gd.appId = appId;

        QJsonObject gameObj = it.value().toObject();
        gd.name = gameObj["name"].toString().toStdString();

        QJsonObject tagsObj = gameObj["tags"].toObject();
        for (auto tagIt = tagsObj.begin(); tagIt != tagsObj.end(); ++tagIt) {
            double weight = tagIt.value().toDouble();
            if (weight > 0.0) {
                gd.tags[tagIt.key().toStdString()] = weight;
            }
        }

        if (!gd.name.empty() && !gd.tags.empty()) {
            m_catalog[gd.appId] = gd;
        }
    }

    emit statusUpdated(QString("Loaded %1 games from JSON.").arg(m_catalog.size()));
    return !m_catalog.empty();
}

void SteamRecommender::recommendForUser(const std::string& apiKey, const std::string& steamId64, int targetK) {
    if (m_catalog.empty()) {
        emit errorOccurred("Game catalog is empty. Load a JSON file first.");
        return;
    }

    m_ownedAppIds.clear();
    m_recentGames.clear();

    emit statusUpdated("Fetching full game library...");
    std::string ownedUrl = "https://api.steampowered.com/IPlayerService/GetOwnedGames/v0001/?key="
                           + apiKey + "&steamid=" + steamId64
                           + "&include_appinfo=1&include_played_free_games=1&format=json";
    std::string ownedJson = fetchUrl(ownedUrl);

    if (ownedJson.empty()) {
        emit errorOccurred("Failed to reach Steam API. Check your API key and internet connection.");
        return;
    }

    QJsonObject resp = QJsonDocument::fromJson(QByteArray::fromStdString(ownedJson)).object()["response"].toObject();
    QJsonArray games = resp["games"].toArray();

    if (games.isEmpty()) {
        emit errorOccurred("No games found. Make sure your Steam profile & game details are set to Public.");
        return;
    }

    for (const QJsonValue& val : games) {
        QJsonObject obj = val.toObject();
        int appId = obj["appid"].toInt();
        if (appId == kWallpaperEngineAppId) continue;

        int playtimeForever = obj["playtime_forever"].toInt();
        if (playtimeForever > 0) {
            m_ownedAppIds.insert(appId);
        }

        // Ignore games with less than 30 minutes played
        if (playtimeForever >= 30) {
            GameData gd;
            gd.appId = appId;
            gd.name = obj["name"].toString().toStdString();
            gd.playtimeWeight = std::log(1.0 + (playtimeForever / 60.0));

            if (m_catalog.count(appId) > 0) {
                gd.tags = m_catalog[appId].tags;
            } else {
                // Fallback to SteamSpy if not in local catalog
                emit statusUpdated(QString("Fetching tags for %1...").arg(QString::fromStdString(gd.name)));
                std::string spyUrl = "https://steamspy.com/api.php?request=appdetails&appid=" + std::to_string(appId);
                std::string spyJson = fetchUrl(spyUrl);

                if (!spyJson.empty()) {
                    // SteamSpy gives raw vote counts. Convert them to the same rank weights as the
                    // catalog (build_catalog.py): keep the top 20 tags, tag at position l gets L - l.
                    QJsonObject tagsObj = QJsonDocument::fromJson(QByteArray::fromStdString(spyJson)).object()["tags"].toObject();
                    std::vector<std::pair<double, std::string>> votes;
                    for (auto it = tagsObj.begin(); it != tagsObj.end(); ++it) {
                        votes.push_back({it.value().toDouble(), it.key().toStdString()});
                    }
                    std::sort(votes.begin(), votes.end(),
                              [](const auto& a, const auto& b) { return a.first > b.first; });
                    if (votes.size() > 20) votes.resize(20);
                    const int L = static_cast<int>(votes.size());
                    for (int l = 0; l < L; ++l) {
                        gd.tags[votes[l].second] = static_cast<double>(L - l);
                    }
                }
            }

            if (!gd.tags.empty()) {
                m_recentGames[appId] = gd;
            }
        }
    }

    if (m_recentGames.empty()) {
        emit errorOccurred("No played games with recorded playtime were found.");
        return;
    }

    emit statusUpdated(QString("Running SVD math across %1 played games (k = %2)...")
                           .arg(m_recentGames.size()).arg(targetK));
    std::vector<Recommendation> results = computeSVD(targetK);

    if (results.empty()) {
        emit errorOccurred("Not enough matching tags to compute recommendations.");
    } else {
        emit statusUpdated(QString("Recommendations complete (k = %1).").arg(targetK));
        emit recommendationsReady(results);
    }
}

std::vector<Recommendation> SteamRecommender::computeSVD(int targetK) {
    m_viz = VizData();

    std::vector<GameData> allGames;
    std::vector<int> playedIndices;
    std::vector<int> candidateIndices;

    for (const auto& pair : m_recentGames) {
        if (!pair.second.tags.empty()) {
            playedIndices.push_back(static_cast<int>(allGames.size()));
            allGames.push_back(pair.second);
        }
    }

    for (const auto& pair : m_catalog) {
        if (m_ownedAppIds.count(pair.first) == 0 && !pair.second.tags.empty()) {
            candidateIndices.push_back(static_cast<int>(allGames.size()));
            allGames.push_back(pair.second);
        }
    }

    if (playedIndices.empty() || candidateIndices.empty()) {
        return {};
    }

    std::map<std::string, int> tagToCol;
    for (const auto& game : allGames) {
        for (const auto& tagPair : game.tags) {
            if (tagToCol.count(tagPair.first) == 0) {
                int col = static_cast<int>(tagToCol.size());
                tagToCol[tagPair.first] = col;
            }
        }
    }

    int numGames = static_cast<int>(allGames.size());
    int numTags = static_cast<int>(tagToCol.size());

    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(numGames, numTags);
    for (int i = 0; i < numGames; ++i) {
        for (const auto& tagPair : allGames[i].tags) {
            int col = tagToCol[tagPair.first];
            A(i, col) = tagPair.second;
        }
        double rowNorm = A.row(i).norm();
        if (rowNorm > 1e-9) {
            A.row(i) /= rowNorm;
        }
    }

    std::map<std::string, double> userTagPreferences;
    for (int idx : playedIndices) {
        double w = allGames[idx].playtimeWeight;
        for (const auto& tagPair : allGames[idx].tags) {
            int col = tagToCol[tagPair.first];
            userTagPreferences[tagPair.first] += w * A(idx, col);
        }
    }

    Eigen::BDCSVD<Eigen::MatrixXd> svd(A, Eigen::ComputeThinU | Eigen::ComputeThinV);
    int k = std::min({targetK, static_cast<int>(svd.singularValues().size()), numGames, numTags});

    Eigen::MatrixXd embeddings = svd.matrixU().leftCols(k) * svd.singularValues().head(k).asDiagonal();

    Eigen::RowVectorXd userVector = Eigen::RowVectorXd::Zero(k);
    double weightSum = 0.0;
    for (int idx : playedIndices) {
        double w = allGames[idx].playtimeWeight;
        userVector += w * embeddings.row(idx);
        weightSum += w;
    }
    if (weightSum > 1e-9) {
        userVector /= weightSum;
    }
    double userNorm = userVector.norm();

    std::vector<Recommendation> recommendations;
    for (int idx : candidateIndices) {
        Eigen::RowVectorXd candVec = embeddings.row(idx);
        double candNorm = candVec.norm();
        if (candNorm > 1e-9 && userNorm > 1e-9) {
            double sim = userVector.dot(candVec) / (userNorm * candNorm);

            std::vector<std::pair<double, std::string>> sharedTags;
            for (const auto& tagPair : allGames[idx].tags) {
                auto it = userTagPreferences.find(tagPair.first);
                if (it != userTagPreferences.end() && it->second > 0.0) {
                    int col = tagToCol[tagPair.first];
                    double overlapScore = it->second * A(idx, col);
                    sharedTags.push_back({overlapScore, tagPair.first});
                }
            }
            std::sort(sharedTags.rbegin(), sharedTags.rend());

            std::string topTagsStr;
            int tagLimit = std::min(3, static_cast<int>(sharedTags.size()));
            for (int t = 0; t < tagLimit; ++t) {
                if (t > 0) topTagsStr += ", ";
                topTagsStr += sharedTags[t].second;
            }
            if (topTagsStr.empty()) {
                topTagsStr = "Latent Concept Match";
            }

            recommendations.push_back({allGames[idx].appId, allGames[idx].name, sim, topTagsStr});
        }
    }

    std::sort(recommendations.begin(), recommendations.end(), [](const Recommendation& a, const Recommendation& b) {
        return a.similarityScore > b.similarityScore;
    });

    // Pack data for 3D viewer
    if (!recommendations.empty()) {
        VizData viz;

        const int axisBase = (k >= 4) ? 1 : 0;
        auto place = [&](VizNode& node, const Eigen::RowVectorXd& e) {
            float c[3] = {0.0f, 0.0f, 0.0f};
            for (int a = 0; a < 3; ++a) {
                const int col = axisBase + a;
                if (col < k) c[a] = static_cast<float>(e(col));
            }
            node.x = c[0];
            node.y = c[1];
            node.z = c[2];
        };

        std::unordered_map<int, int> playedNode;
        std::unordered_map<int, std::pair<int, int>> candInfo;

        for (int idx : playedIndices) {
            VizNode n;
            n.appId = allGames[idx].appId;
            n.name = allGames[idx].name;
            n.kind = VizNode::Played;
            n.weight = allGames[idx].playtimeWeight;
            place(n, embeddings.row(idx));
            playedNode[n.appId] = static_cast<int>(viz.nodes.size());
            viz.nodes.push_back(n);
        }

        for (int idx : candidateIndices) {
            VizNode n;
            n.appId = allGames[idx].appId;
            n.name = allGames[idx].name;
            n.kind = VizNode::Candidate;
            place(n, embeddings.row(idx));
            candInfo[n.appId] = {static_cast<int>(viz.nodes.size()), idx};
            viz.nodes.push_back(n);
        }

        const int topCount = std::min(50, static_cast<int>(recommendations.size()));
        constexpr int kLinksPerRecommendation = 2;

        for (int r = 0; r < topCount; ++r) {
            const Recommendation& rec = recommendations[r];
            auto info = candInfo.find(rec.appId);
            if (info == candInfo.end()) continue;

            const int nodeIdx = info->second.first;
            const int candIdx = info->second.second;

            VizNode& node = viz.nodes[nodeIdx];
            node.kind = VizNode::Recommended;
            node.rank = r + 1;
            node.score = rec.similarityScore;
            node.tags = rec.matchingTags;

            const Eigen::RowVectorXd candVec = embeddings.row(candIdx);
            const double candNorm = candVec.norm();
            if (candNorm < 1e-9) continue;

            struct Contribution { double value; int playedIdx; };
            std::vector<Contribution> contributions;
            for (int pi : playedIndices) {
                const Eigen::RowVectorXd recVec = embeddings.row(pi);
                const double recNorm = recVec.norm();
                if (recNorm < 1e-9) continue;
                const double cosine = recVec.dot(candVec) / (recNorm * candNorm);
                const double value = allGames[pi].playtimeWeight * cosine;
                if (value > 0.0) contributions.push_back({value, pi});
            }
            std::sort(contributions.begin(), contributions.end(),
                      [](const Contribution& a, const Contribution& b) { return a.value > b.value; });

            const int linkCount = std::min(kLinksPerRecommendation, static_cast<int>(contributions.size()));
            for (int c = 0; c < linkCount; ++c) {
                const int pi = contributions[c].playedIdx;

                std::string bestTag;
                double bestVal = 0.0;
                for (const auto& tagPair : allGames[candIdx].tags) {
                    const int col = tagToCol[tagPair.first];
                    const double v = A(candIdx, col) * A(pi, col);
                    if (v > bestVal) {
                        bestVal = v;
                        bestTag = tagPair.first;
                    }
                }

                VizLink link;
                link.from = nodeIdx;
                link.to = playedNode[allGames[pi].appId];
                link.sharedTag = bestTag;
                link.strength = contributions[c].value;
                viz.links.push_back(link);
            }
        }

        m_viz = std::move(viz);
    }

    return recommendations;
}