#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QFileDialog>
#include <QMessageBox>
#include <QMetaType>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include "SteamRecommender.h"
#include "galaxyview.h"
#include <thread>
#include <algorithm>

// Look for games.json next to the executable, then in the usual repo locations.
static QString findDefaultCatalog() {
    const QString exeDir = QCoreApplication::applicationDirPath();
    const QString cwd = QDir::currentPath();
    const QStringList candidates = {
        exeDir + "/games.json",
        cwd + "/games.json",
        cwd + "/data/games.json",
        exeDir + "/../data/games.json",
        exeDir + "/../../data/games.json",
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) return QDir::cleanPath(path);
    }
    return "games.json";
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    qRegisterMetaType<std::vector<Recommendation>>("std::vector<Recommendation>");

    QWidget window;
    window.setWindowTitle("Steam SVD Game Recommender");
    window.resize(800, 550);

    auto* layout = new QVBoxLayout(&window);

    auto* fileLayout = new QHBoxLayout();
    auto* jsonPathEdit = new QLineEdit(findDefaultCatalog());
    auto* browseBtn = new QPushButton("Browse JSON...");
    fileLayout->addWidget(new QLabel("Catalog JSON:"));
    fileLayout->addWidget(jsonPathEdit);
    fileLayout->addWidget(browseBtn);
    layout->addLayout(fileLayout);

    auto* apiKeyEdit = new QLineEdit();
    apiKeyEdit->setPlaceholderText("Enter Steam Web API Key");
    apiKeyEdit->setEchoMode(QLineEdit::Password);

    auto* steamIdEdit = new QLineEdit();
    steamIdEdit->setPlaceholderText("Enter 64-bit SteamID (e.g., 76561197960435530)");

    auto* kLayout = new QHBoxLayout();
    auto* kSpinBox = new QSpinBox();
    kSpinBox->setRange(2, 500);  // values above the number of tags mean k = r (no truncation)
    kSpinBox->setValue(20);
    kLayout->addWidget(new QLabel("SVD Latent Dimensions (k):"));
    kLayout->addWidget(kSpinBox);
    kLayout->addStretch();

    auto* recommendBtn = new QPushButton("Run SVD Recommendation");
    auto* viewBtn = new QPushButton("Open 3D Galaxy View");
    viewBtn->setEnabled(false);
    viewBtn->setToolTip("Run a recommendation first");
    auto* statusLabel = new QLabel("Loading initial JSON catalog...");

    layout->addWidget(apiKeyEdit);
    layout->addWidget(steamIdEdit);
    layout->addLayout(kLayout);
    layout->addWidget(recommendBtn);
    layout->addWidget(viewBtn);
    layout->addWidget(statusLabel);

    auto* table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({"App ID", "Game Name", "Match Score", "Top Matching Tags"});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table);

    SteamRecommender recommender;
    std::thread workerThread;
    VizData latestViz;

    auto runInBackground = [&](auto task) {
        if (workerThread.joinable()) {
            workerThread.join();
        }
        workerThread = std::thread(task);
    };

    QObject::connect(&recommender, &SteamRecommender::statusUpdated, &window, [&](const QString& status) {
        statusLabel->setText(status);
        if (status.startsWith("Loaded ")) {
            browseBtn->setEnabled(true);
            recommendBtn->setEnabled(true);
        }
    });

    QObject::connect(&recommender, &SteamRecommender::errorOccurred, &window, [&](const QString& msg) {
        recommendBtn->setEnabled(true);
        browseBtn->setEnabled(true);
        statusLabel->setText("Error: " + msg);
        QMessageBox::warning(&window, "Error", msg);
    });

    QObject::connect(&recommender, &SteamRecommender::recommendationsReady, &window, [&](const std::vector<Recommendation>& results) {
        recommendBtn->setEnabled(true);
        browseBtn->setEnabled(true);
        int count = std::min(50, static_cast<int>(results.size()));
        table->setRowCount(count);
        for (int i = 0; i < count; ++i) {
            table->setItem(i, 0, new QTableWidgetItem(QString::number(results[i].appId)));
            table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(results[i].name)));
            table->setItem(i, 2, new QTableWidgetItem(QString::number(results[i].similarityScore * 100.0, 'f', 1) + "%"));
            table->setItem(i, 3, new QTableWidgetItem(QString::fromStdString(results[i].matchingTags)));
        }

        latestViz = recommender.vizData();
        viewBtn->setEnabled(!latestViz.empty());
        viewBtn->setToolTip(QString());
    });

    // Load initial catalog
    browseBtn->setEnabled(false);
    recommendBtn->setEnabled(false);
    std::string initialPath = jsonPathEdit->text().toStdString();
    runInBackground([&recommender, initialPath]() {
        recommender.loadCatalogFromJson(initialPath);
    });

    // Browse for JSON catalog
    QObject::connect(browseBtn, &QPushButton::clicked, [&]() {
        QString path = QFileDialog::getOpenFileName(&window, "Select Steam Games JSON", "", "JSON Files (*.json)");
        if (!path.isEmpty()) {
            jsonPathEdit->setText(path);
            std::string pathStr = path.toStdString();
            statusLabel->setText("Loading JSON catalog in background...");
            browseBtn->setEnabled(false);
            recommendBtn->setEnabled(false);

            runInBackground([&recommender, pathStr]() {
                recommender.loadCatalogFromJson(pathStr);
            });
        }
    });

    // Run recommendation
    QObject::connect(recommendBtn, &QPushButton::clicked, [&]() {
        std::string jsonPath = jsonPathEdit->text().toStdString();
        std::string apiKey = apiKeyEdit->text().trimmed().toStdString();
        std::string steamId = steamIdEdit->text().trimmed().toStdString();
        int targetK = kSpinBox->value();

        recommendBtn->setEnabled(false);
        browseBtn->setEnabled(false);

        runInBackground([&recommender, jsonPath, apiKey, steamId, targetK]() {
            if (recommender.catalogSize() == 0 && !recommender.loadCatalogFromJson(jsonPath)) {
                return;
            }
            recommender.recommendForUser(apiKey, steamId, targetK);
        });
    });

    // Open 3D galaxy window
    QObject::connect(viewBtn, &QPushButton::clicked, [&]() {
        auto* view = new GalaxyView(latestViz, &window);
        view->setAttribute(Qt::WA_DeleteOnClose);
        view->show();
    });

    window.show();
    int exitCode = app.exec();

    if (workerThread.joinable()) {
        workerThread.join();
    }
    return exitCode;
}