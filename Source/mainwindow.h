#pragma once
#include <QMainWindow>
#include <QStringList>
#include <QVector>
#include "Database.h"
class QComboBox;
class QLineEdit;

namespace Ui { class MainWindow; class Workspace; }
class QTableWidget;
class DataGraphic;
struct TableDisplay {
    QString name;
    QStringList columns, types;
    QList<QStringList> rows;
};
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
private:
    Ui::MainWindow *ui;
    Ui::Workspace *view;
    QWidget *workspace;
    DataGraphic *distribution, *matchesGraphic, *orderGraphic, *schemaGraphic;
    QVector<TableDisplay> data;
    int current = 0;
    dbx::Database database;
    bool dirty=false;
    QComboBox *benchColumn, *benchOrder;
    QLineEdit *benchValue;
    bool saveDatabase(dbx::Database &db);
    bool confirmChanges();
    void chooseDatabase(bool create);
    void importDatabase();
    void openPath(QString path,bool create);
    void updateRecentFiles(const QString &path={});
    void changed();
    void updateSaveBadge();
    void closeEvent(QCloseEvent *event) override;
    void navigate(int page);
    void refresh();
    void showRecords();
    void schemaDialog();
    void recordDialog(bool editing);
    void configureLab(bool sorting);
    void runLab(bool sorting);
    void benchmark();
};
