#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <Eigen/Dense>
#include "Vizdata.h"

struct GameData {
    int appId = 0;
    std::string name;
    double playtimeWeight = 0.0;
    std::map<std::string, double> tags;
};

struct Recommendation {
    int appId;
    std::string name;
    double similarityScore;
    std::string matchingTags;
};

class SteamRecommender : public QObject {
    Q_OBJECT
public:
    explicit SteamRecommender(QObject* parent = nullptr);
    const VizData& vizData() const { return m_viz; }
    bool loadCatalogFromJson(const std::string& jsonFilePath);
    void recommendForUser(const std::string& apiKey, const std::string& steamId64, int targetK = 20);
    int catalogSize() const { return static_cast<int>(m_catalog.size()); }

signals:
    void statusUpdated(const QString& status);
    void recommendationsReady(const std::vector<Recommendation>& results);
    void errorOccurred(const QString& message);

private:
    std::string fetchUrl(const std::string& url);
    std::vector<Recommendation> computeSVD(int targetK);
    VizData m_viz;
    std::map<int, GameData> m_catalog;
    std::set<int> m_ownedAppIds;
    std::map<int, GameData> m_recentGames;
};