#include "Storage.h"
#include "DatabaseImport.h"
#include "Benchmark.h"
#include <QFileDialog>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QInputDialog>
#include <QCloseEvent>
#include <QSettings>
#include <QtConcurrentRun>
#include <QProgressDialog>
#include <QFutureWatcher>
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "ui_workspace.h"
#include "ui_schema.h"
#include "ui_record.h"
#include <QHeaderView>
#include <QMessageBox>
#include <QSvgRenderer>
#include <QPainter>
#include <QScreen>
#include <QIntValidator>
#include <algorithm>
#include <numeric>

// Draw in logical coordinates so charts stay sharp at any display scale.
class DataGraphic : public QWidget {
    QString title;
    QStringList labels;
    QList<int> values;
    bool ranks;
public:
    DataGraphic(QWidget *page, int position, QString heading, bool showRanks=false)
        : QWidget(page), title(std::move(heading)), ranks(showRanks) {
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setFixedHeight(104);
        static_cast<QVBoxLayout*>(page->layout())->insertWidget(position,this);
    }
    void setData(QStringList names,QList<int> counts) {
        labels=std::move(names); values=std::move(counts);
        QStringList detail;
        for(int i=0;i<labels.size();++i) detail<<labels[i]+" · "+QString::number(values[i]);
        setToolTip(detail.join("\n")); setAccessibleName(title);setAccessibleDescription(toolTip());
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QColor colors[]={"#305ed4","#00897c","#e07830","#8654bf"};
        p.setPen(QColor("#dfe5f2"));p.setBrush(Qt::white);
        p.drawRoundedRect(rect().adjusted(0,0,-1,-1),12,12);
        QFont font=p.font();font.setBold(true);p.setFont(font);
        p.setPen(QColor("#203554"));p.drawText(16,24,title);
        font.setBold(false);p.setFont(font);
        int widthAvailable=width()-32;
        if(values.isEmpty()){p.drawText(16,65,"No records");return;}
        if(ranks){
            int count=qMin(18,int(values.size()));
            int peak=*std::max_element(values.begin(),values.end());
            int cell=widthAvailable/count;
            for(int i=0;i<count;++i){
                int height=30*values[i]/qMax(1,peak)+5;
                p.setPen(Qt::NoPen);p.setBrush(colors[i%4]);
                p.drawRoundedRect(16+i*cell,76-height,qMin(48,cell-3),height,3,3);
                p.setPen(QColor("#4c5c75"));
                p.drawText(16+i*cell,94,p.fontMetrics().elidedText(labels[i],Qt::ElideRight,cell-3));
            }
            return;
        }
        int total=std::accumulate(values.begin(),values.end(),0);
        p.setPen(Qt::NoPen);p.setBrush(QColor("#edf1fa"));
        p.drawRoundedRect(16,41,widthAvailable,16,6,6);
        int cumulative=0;
        for(int i=0;i<values.size() && total;++i){
            int start=qRound(double(cumulative)*widthAvailable/total);
            cumulative+=values[i];
            int end=qRound(double(cumulative)*widthAvailable/total);
            p.setBrush(colors[i%4]);p.drawRoundedRect(16+start,41,qMax(0,end-start-1),16,4,4);
        }
        int shown=qMin(4,int(values.size())),cell=widthAvailable/qMax(1,shown);
        for(int i=0;i<shown;++i){
            int x=16+i*cell;
            p.setPen(Qt::NoPen);p.setBrush(colors[i%4]);p.drawEllipse(x,76,8,8);
            QString caption=labels[i]+"   "+QString::number(values[i]);
            p.setPen(QColor("#384c69"));p.drawText(x+14,85,p.fontMetrics().elidedText(caption,Qt::ElideRight,cell-17));
        }
    }
};

namespace {
// The same visual vocabulary links the welcome illustration and the lab headers.
class StudioArtwork : public QWidget {
    int scene;
public:
    StudioArtwork(int scene,QWidget *parent):QWidget(parent),scene(scene){
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        qreal scale=qMin(width()/260.,height()/140.);
        p.translate((width()-260*scale)/2,(height()-140*scale)/2);
        p.scale(scale,scale);
        const QColor mint("#45d7b7"),gold("#ffc06c"),iris("#b49bff"),sky("#70b6ff");
        p.setPen(Qt::NoPen);p.setBrush(QColor(178,206,250,65));
        for(int x=8;x<260;x+=14)for(int y=8;y<140;y+=14)p.drawEllipse(QPointF(x,y),1.2,1.2);
        auto line=[&](QPointF a,QPointF b,QColor color,int weight){
            p.setPen(QPen(color,weight,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,b);
        };
        if(scene<=2){
            for(int layer=2;layer>=0;--layer){
                qreal y=24+layer*20;
                QPolygonF top{{41,y+28},{132,y-9},{221,y+23},{128,y+64}};
                p.setPen(QPen(sky,1.2));p.setBrush(layer?QColor("#2752a1"):QColor("#417fe8"));p.drawPolygon(top);
                line(top[0],top[3],layer==2?mint:iris,3);line(top[3],top[2],sky,3);
                if(!layer){
                    for(int i=1;i<4;++i)line(top[0]+(top[1]-top[0])*i/4,top[3]+(top[2]-top[3])*i/4,sky,1);
                    line((top[0]+top[3])/2,(top[1]+top[2])/2,sky,1);
                }
            }
            for(QPoint dot:{QPoint(19,82),QPoint(230,36),QPoint(207,114)}){
                line(dot,dot+QPoint(18,-8),mint,2);p.setPen(Qt::NoPen);p.setBrush(gold);p.drawEllipse(dot,4,4);
            }
        }else if(scene==3){
            for(int i=0;i<6;++i){
                p.setPen(QPen(i==3?mint:sky,2));p.setBrush(i==3?QColor("#16847f"):QColor("#234984"));
                p.drawRoundedRect(18+i*39,48,30,34,5,5);
            }
            p.setPen(QPen(gold,5));p.setBrush(Qt::NoBrush);p.drawEllipse(QPoint(150,61),26,26);line({169,82},{194,106},gold,7);
        }else{
            const int heights[]={36,62,45,81,67,99,86};
            for(int i=0;i<7;++i){
                int bar=scene==4?27+i*11:heights[i];
                p.setBrush(i%3==0?mint:i%3==1?sky:iris);p.setPen(Qt::NoPen);p.drawRoundedRect(20+32*i,119-bar,21,bar,4,4);
                if(scene==5 && i)line({30.+32*(i-1),109.-heights[i-1]},{30.+32*i,109.-heights[i]},gold,3);
            }
        }
    }
};
class Logo : public QWidget {
    QSvgRenderer svg{QStringLiteral(":/icons/logo.svg")};
public:
    explicit Logo(int size, QWidget *parent) : QWidget(parent) { setFixedSize(size,size); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        svg.render(&painter, QRectF(rect()));
    }
};

void fill(QTableWidget *grid, const QStringList &columns, const QList<QStringList> &rows) {
    grid->clear();
    grid->setColumnCount(columns.size());
    grid->setHorizontalHeaderLabels(columns);
    grid->setRowCount(rows.size());
    grid->verticalHeader()->hide();
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    grid->verticalHeader()->setDefaultSectionSize(32);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    for (int r=0; r<rows.size(); ++r)
        for (int c=0; c<rows[r].size(); ++c)
            grid->setItem(r,c,new QTableWidgetItem(rows[r][c]));
}
void filterRows(QTableWidget *grid,const QString &text) {
    for(int r=0;r<grid->rowCount();++r) {
        bool visible=false;
        for(int c=0;c<grid->columnCount();++c)
            visible |= grid->item(r,c)->text().contains(text,Qt::CaseInsensitive);
        grid->setRowHidden(r,!visible);
    }
}
QString display(const dbx::Value &value){
    if(auto number=std::get_if<double>(&value))return QString::number(*number,'g',17);
    return QString::fromStdString(dbx::valueToString(value));
}
}

MainWindow::MainWindow(QWidget *parent): QMainWindow(parent),ui(new Ui::MainWindow),view(new Ui::Workspace) {
    ui->setupUi(this);
    ui->brand->setText({});
    ui->brand->setMinimumHeight(29);
    auto brand=new QHBoxLayout(ui->brand);
    brand->setContentsMargins(9,0,0,0);
    brand->addWidget(new Logo(22,ui->brand));
    brand->addWidget(new QLabel("DBX Studio"),1);
    ui->emblem->hide();
    auto copy=new QWidget(ui->hero);
    copy->setLayout(ui->welcomeLayout);
    auto heroRow=new QHBoxLayout(ui->hero);
    heroRow->setContentsMargins(32,18,22,18);
    heroRow->addWidget(copy,3);heroRow->addWidget(new StudioArtwork(0,ui->hero),2);
    ui->welcomeLayout->setContentsMargins(0,8,0,8);
    ui->welcomeLayout->insertStretch(0);ui->welcomeLayout->addStretch();
    ui->title->setAlignment(Qt::AlignLeft);ui->subtitle->setAlignment(Qt::AlignLeft);
    ui->subtitle->setWordWrap(true);ui->leftGap->hide();
    ui->actions->setStretch(0,0);ui->actions->setStretch(3,1);
    ui->content->setContentsMargins(24,22,24,20);
    resize(size().boundedTo(screen()->availableGeometry().size()-QSize(32,72)));

    auto landing=new QWidget;
    ui->workspace->removeItem(ui->content);
    landing->setLayout(ui->content);
    ui->workspace->addWidget(landing);
    workspace=new QWidget;
    view->setupUi(workspace);
    ui->workspace->addWidget(workspace);
    workspace->hide();
    distribution=new DataGraphic(view->overview,1,"Record distribution");
    matchesGraphic=new DataGraphic(view->findPage,2,"Search coverage");
    orderGraphic=new DataGraphic(view->sortPage,2,"Original row positions in sorted order · first 18",true);
    schemaGraphic=new DataGraphic(view->benchPage,1,"Column types in the selected dataset");
    QList<QPushButton*> nav{ui->dashboard,ui->explorer,ui->search,ui->sorting,ui->performance};
    for(int i=0;i<nav.size();++i) {
        QIcon states;
        for(bool active:{false,true}){
            QPixmap glyph=nav[i]->icon().pixmap(QSize(48,48));
            QPainter tint(&glyph);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(glyph.rect(),active?QColor(Qt::white):QColor("#bdd4ff"));
            tint.end();
            states.addPixmap(glyph,QIcon::Normal,active?QIcon::On:QIcon::Off);
        }
        nav[i]->setIcon(states);
        nav[i]->setCheckable(true);
        nav[i]->setAutoExclusive(true);
        connect(nav[i],&QPushButton::clicked,this,[this,i]{navigate(i);});
        connect(view->pages,&QStackedWidget::currentChanged,nav[i],[button=nav[i],i](int p){button->setChecked(p==i);});
    }
    ui->dashboard->setChecked(true);
    auto welcome=new QPushButton(QIcon(":/icons/logo.svg"),"Welcome");
    welcome->setCheckable(true);
    welcome->setAutoExclusive(true);
    ui->navigation->addWidget(welcome);
    welcome->setChecked(true);
    ui->barTitle->clear();
    connect(welcome,&QPushButton::clicked,this,[this,landing]{
        workspace->hide();landing->show();ui->barTitle->clear();updateRecentFiles();
    });
    connect(ui->create,&QPushButton::clicked,this,[this]{chooseDatabase(true);});
    connect(ui->open,&QPushButton::clicked,this,[this]{chooseDatabase(false);});
    auto import=new QPushButton(QIcon(":/icons/create.svg"),"Import Database");
    import->setObjectName("importDatabase");
    ui->actions->insertWidget(3,import);
    connect(import,&QPushButton::clicked,this,&MainWindow::importDatabase);
    ui->sectionTitle->hide();ui->recentCard->hide();
    auto sample=new QFrame(landing);sample->setProperty("card",true);
    auto sampleRow=new QHBoxLayout(sample);sampleRow->setContentsMargins(18,12,18,12);
    auto sampleIcon=new QLabel;sampleIcon->setPixmap(QIcon(":/icons/logo.svg").pixmap(28,28));sampleRow->addWidget(sampleIcon);
    auto details=new QVBoxLayout;
    auto sampleTitle=new QLabel("Sample database");sampleTitle->setProperty("role","heading");
    details->addWidget(sampleTitle);details->addWidget(new QLabel("Students, products, courses and enrollments"));sampleRow->addLayout(details,1);
    auto sampleCopy=new QPushButton("Save a sample copy…");sampleRow->addWidget(sampleCopy);
    ui->content->insertWidget(1,sample);
    connect(sampleCopy,&QPushButton::clicked,this,[this]{
        QString path=QFileDialog::getSaveFileName(this,"Save a sample copy","SampleDatabase.dbx","DBX database (*.dbx)",nullptr,QFileDialog::DontConfirmOverwrite);
        if(path.isEmpty())return;
        if(!path.endsWith(".dbx",Qt::CaseInsensitive))path+=".dbx";
        if(QFileInfo::exists(path)){QMessageBox::information(this,"Sample database","Choose a new file name for your sample copy.");return;}
        QFile source(":/sample.dbx");
        QFile copy(path);
        if(!source.open(QIODevice::ReadOnly)||!copy.open(QIODevice::WriteOnly|QIODevice::NewOnly)){QMessageBox::warning(this,"Sample database","Could not create the sample copy.");return;}
        auto bytes=source.readAll();
        if(bytes.isEmpty()||copy.write(bytes)!=bytes.size()||!copy.flush()){copy.remove();QMessageBox::warning(this,"Sample database","Could not write the sample copy.");return;}
        copy.close();openPath(path,false);
    });
    ui->footer->setText("Create or open a .dbx file to begin.");
    auto save=new QPushButton("Save");save->setObjectName("saveDatabase");
    save->setFixedWidth(84);
    ui->header->setStretch(0,1);
    save->setShortcut(QKeySequence::Save);
    ui->header->addWidget(save);
    connect(save,&QPushButton::clicked,this,[this]{if(!database.path.empty() && saveDatabase(database)){dirty=false;updateSaveBadge();}});
    setStyleSheet(styleSheet()+R"(
      #sidebar QPushButton {background:transparent;color:#35435d;text-align:left;}
      #sidebar QPushButton:hover {background:#edf2ff;}
      #sidebar QPushButton:checked {background:#355fff;color:white;}
      #emblem {background:transparent;padding:0;}
      QFrame#hero {background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #edf3ff,stop:0.54 #ffffff,stop:1 #e9f8f4);}
      #empty {font-size:18px;font-weight:600;color:#203554;}
      #card2 {background:#eef3ff;} #card5 {background:#e9f8f4;} #card8 {background:#fff4eb;}
      #Workspace QPushButton#sortRun,#Workspace QPushButton#findRun {text-align:center;}
      QFrame[card="true"] {background:white;border:1px solid #e2e7f1;border-radius:12px;}
      QLabel[role="heading"] {font-size:16px;font-weight:600;color:#142846;}
      QLabel[role="metric"] {font-size:23px;font-weight:600;color:#154a87;}
      QLabel[role="caption"] {font-size:11px;color:#5b6980;}
      #Workspace QPushButton,QDialog QPushButton {background:#edf2ff;color:#233857;border-radius:6px;padding:7px 11px;}
      #Workspace QPushButton:hover,QDialog QPushButton:hover {background:#dfe7ff;}
      #Workspace QPushButton[role="primary"],QDialog QPushButton[role="primary"] {background:#355fff;color:white;}
      QLineEdit,QComboBox {background:#f1f4fc;border:1px solid #e0e6f2;border-radius:5px;padding:6px;}
      QLineEdit:focus,QComboBox:focus {border-color:#5575ff;}
      QTableWidget,QListWidget,QScrollArea {border:0;background:white;alternate-background-color:#f6f8fd;selection-background-color:#dce6ff;selection-color:#173764;}
      QHeaderView::section {background:#edf2fc;border:0;padding:7px;color:#43516a;}
      QListWidget::item {padding:8px;} QListWidget::item:selected {background:#355fff;color:white;}
      QDialog {background:#f5f8fd;}
      #centralwidget {background:#e9eef7;}
      QFrame#sidebar {background:#152c55;border:0;}
      #sidebar QLabel {color:white;font-size:16px;font-weight:700;}
      #sidebar QPushButton {color:#d8e7ff;font-size:13px;padding:10px 12px;}
      #sidebar QPushButton:hover {background:#203e69;}
      #sidebar QPushButton:checked {background:#285ed2;border:1px solid #527fe0;}
      QFrame#hero,QFrame#pageBanner {background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #142c59,stop:0.57 #204989,stop:1 #214f87);border:none;border-radius:14px;}
      #title {font-size:32px;font-weight:700;color:white;} #subtitle {font-size:14px;color:#dbe8ff;}
      #pageHeading {color:white;font-size:23px;font-weight:700;}
      #create,#saveDatabase {background:#2555ca;color:white;padding:9px 14px;border-radius:7px;}
      #open {background:#f4f7ff;color:#16366b;padding:9px 14px;}
      #importDatabase {background:#34747c;color:white;padding:9px 14px;}
      #importDatabase:hover {background:#26646c;}
      #saveDatabase:disabled {background:#e1e7f2;color:#556681;}
      #barTitle {font-size:15px;color:#203e6a;}
      QFrame[card="true"] {border:1px solid #cbd6e8;border-radius:10px;}
      QFrame#card2 {background:#e1ebff;border-top:3px solid #3767d8;}
      QFrame#card5 {background:#d9f2eb;border-top:3px solid #138b78;}
      QFrame#card8 {background:#fff0dd;border-top:3px solid #dd8634;}
      #Workspace QPushButton,QDialog QPushButton {background:#e0e9fa;color:#183863;text-align:center;}
      #Workspace QPushButton[role="primary"],QDialog QPushButton[role="primary"] {background:#2355c7;color:white;}
      QLineEdit,QComboBox {background:#f8faff;border:1px solid #b6c6df;}
      QComboBox {padding-right:28px;}
      QComboBox::drop-down {subcontrol-origin:border;subcontrol-position:top right;width:26px;border:0;background:transparent;}
      QComboBox::down-arrow {image:url(:/icons/chevron-down.svg);width:14px;height:14px;}
      QComboBox QAbstractItemView {background:white;color:#183863;selection-background-color:#dbe7ff;selection-color:#183863;border:1px solid #b6c6df;}
      QHeaderView::section {background:#dce6f6;color:#203b64;font-weight:600;padding:8px;}
      QTableWidget {alternate-background-color:#f0f4fb;selection-background-color:#c7dbff;}
      #footer {background:#dde7f6;color:#29456d;}
      QDialog QLabel[role="heading"] {background:#1c3e76;color:white;border-radius:8px;padding:12px;font-size:18px;}
      #status {color:#365579;font-weight:600;}
      #pageSubtitle {color:#d3e5ff;font-size:12px;}
      QListWidget#tables {outline:none;border:1px solid transparent;border-radius:7px;}
      QListWidget#tables:focus {border-color:#b2c7ec;}
      QListWidget#tables::item {padding:8px;margin:2px;border-radius:6px;}
      QListWidget#tables::item:hover {background:#e1ebff;color:#173765;}
      QListWidget#tables::item:selected {background:#295ac9;color:white;}
      QListWidget#tables::item:selected:hover {background:#204eaf;color:white;}
      QPushButton:enabled:hover,#Workspace QPushButton:enabled:hover,QDialog QPushButton:enabled:hover,
      #open:enabled:hover {background:#c8dafa;color:#123265;}
      #create:enabled:hover,#saveDatabase:enabled:hover,#Workspace QPushButton[role="primary"]:enabled:hover,
      QDialog QPushButton[role="primary"]:enabled:hover {background:#1745ab;color:white;}
      #sidebar QPushButton:enabled:hover {background:#294978;color:white;}
      #sidebar QPushButton:checked:enabled:hover {background:#346ddd;color:white;}
      QComboBox:enabled:hover,QLineEdit:enabled:hover {border-color:#668ad0;background:#f1f6ff;}
    )");
    view->findRun->setText("Search");view->sortRun->setText("Sort");
    view->findAlgorithm->clear();view->sortAlgorithm->clear();
    for(int i=0;i<8;++i)view->findAlgorithm->addItem(dbx::searchAlgorithmName(static_cast<dbx::SearchAlgorithm>(i)));
    for(int i=0;i<6;++i)view->sortAlgorithm->addItem(dbx::sortAlgorithmName(static_cast<dbx::SortAlgorithm>(i)));
    auto drop=new QPushButton("Delete Table");
    view->addTable->parentWidget()->layout()->addWidget(drop);
    connect(drop,&QPushButton::clicked,this,[this]{
        if(data.isEmpty() || QMessageBox::question(this,"Delete table","Delete "+data[current].name+" and all its records?")!=QMessageBox::Yes)return;
        std::string error;
        auto name=database.tables[current].name;
        if(dbx::deleteTable(database,name,error)){current=0;changed();}
    });
    auto controls=new QHBoxLayout;
    benchColumn=new QComboBox; benchValue=new QLineEdit;benchOrder=new QComboBox;
    benchValue->setPlaceholderText("Search value");benchOrder->addItems({"Ascending","Descending"});
    controls->addWidget(new QLabel("Column"));controls->addWidget(benchColumn);controls->addWidget(benchValue);controls->addWidget(benchOrder);
    auto measure=new QPushButton("Run Benchmark");controls->addWidget(measure);
    static_cast<QVBoxLayout*>(view->benchPage->layout())->insertLayout(1,controls);
    connect(measure,&QPushButton::clicked,this,&MainWindow::benchmark);
    auto generate=new QPushButton("Generate records");controls->addWidget(generate);
    connect(generate,&QPushButton::clicked,this,[this]{
        int i=view->benchTable->currentIndex();if(i<0)return;
        bool ok;int count=QInputDialog::getInt(this,"Generate records","Records to add",100,1,1000000,1,&ok);
        std::string error;
        if(ok && dbx::Benchmark::generateRecords(database.tables[i],count,error))changed();
        else if(ok)QMessageBox::warning(this,"Generate records",QString::fromStdString(error));
    });
    connect(view->newTable,&QPushButton::clicked,this,&MainWindow::schemaDialog);
    connect(view->addTable,&QPushButton::clicked,this,&MainWindow::schemaDialog);
    for(auto b:{view->newRecord,view->add}) connect(b,&QPushButton::clicked,this,[this]{recordDialog(false);});
    connect(view->edit,&QPushButton::clicked,this,[this]{recordDialog(true);});
    connect(view->remove,&QPushButton::clicked,this,[this]{
        int r=view->records->currentRow();
        if(r>=0 && !view->records->isRowHidden(r) && QMessageBox::question(this,"Delete record","Delete the selected record?")==QMessageBox::Yes){
            std::string error;auto &table=database.tables[current];
            if(dbx::deleteRecord(table,table.records[r].id,error))changed();
        }
    });
    connect(view->tables,&QListWidget::currentRowChanged,this,[this](int r){if(r>=0){current=r;showRecords();}});
    connect(view->catalog,&QTableWidget::cellDoubleClicked,this,[this](int r,int){view->tables->setCurrentRow(r);navigate(1);});
    connect(view->filter,&QLineEdit::textChanged,this,[this](const QString &s){filterRows(view->records,s);});
    connect(view->filterTables,&QLineEdit::textChanged,this,[this](const QString &s){filterRows(view->catalog,s);});
    connect(view->goSearch,&QPushButton::clicked,this,[this]{navigate(2);});
    connect(view->goBench,&QPushButton::clicked,this,[this]{navigate(view->pages->indexOf(view->benchPage));});
    for(bool sort:{false,true}){
        auto tables=sort?view->sortTable:view->findTable;
        auto run=sort?view->sortRun:view->findRun;
        connect(tables,&QComboBox::currentIndexChanged,this,[this,sort]{configureLab(sort);});
        connect(run,&QPushButton::clicked,this,[this,sort]{runLab(sort);});
        auto reset=[this,sort]{configureLab(sort);};
        connect(sort?view->sortAlgorithm:view->findAlgorithm,&QComboBox::currentIndexChanged,this,reset);
        connect(sort?view->sortColumn:view->findColumn,&QComboBox::currentIndexChanged,this,[this,sort]{
            if(sort){fill(view->sortResults,{},{});fill(view->comparison,{},{});orderGraphic->setData({},{});view->sortCount->setText("—");view->sortOrder->setText("—");}
            else{fill(view->findResults,{},{});matchesGraphic->setData({},{});view->findStatus->setText("Ready to search");}
        });
    }
    connect(view->query,&QLineEdit::textChanged,this,[this]{fill(view->findResults,{},{});matchesGraphic->setData({},{});view->findStatus->setText("Ready to search");});
    connect(view->order,&QComboBox::currentIndexChanged,this,[this]{configureLab(true);});
    auto clearBenchmark=[this]{fill(view->benchmarks,{},{});};
    connect(benchColumn,&QComboBox::currentIndexChanged,this,clearBenchmark);
    connect(benchOrder,&QComboBox::currentIndexChanged,this,clearBenchmark);
    connect(benchValue,&QLineEdit::textChanged,this,clearBenchmark);
    connect(view->benchType,&QComboBox::currentIndexChanged,this,[this,clearBenchmark](int i){benchValue->setVisible(!i);benchOrder->setVisible(i);clearBenchmark();});
    benchOrder->hide();
    connect(view->benchTable,&QComboBox::currentIndexChanged,this,[this](int i){
        benchColumn->clear();schemaGraphic->setData({},{});
        if(i<0)return;
        benchColumn->addItems(data[i].columns);
        QStringList types;QList<int> counts;
        for(const auto &type:data[i].types){int j=types.indexOf(type);if(j<0){types<<type;counts<<1;}else ++counts[j];}
        schemaGraphic->setData(types,counts);
    });
    QStringList pageNames={"Dashboard","Data Explorer","Search Lab","Sorting Lab","Performance Lab"};
    const QStringList subtitles={
        "See how your records are distributed across tables.",
        "Browse tables, inspect records, and edit their values.",
        "Find matching records and compare lookup costs.",
        "Sort a column and compare the original and sorted rows.",
        "Measure algorithm speed and comparisons on the same dataset."
    };
    view->tables->setMouseTracking(true);
    for(int i=0;i<view->pages->count();++i){
        auto page=view->pages->widget(i);
        auto banner=new QFrame(page);banner->setObjectName("pageBanner");banner->setFixedHeight(76);
        auto strip=new QHBoxLayout(banner);strip->setContentsMargins(20,2,12,2);
        auto headings=new QVBoxLayout;headings->setSpacing(2);headings->setAlignment(Qt::AlignVCenter);
        auto title=new QLabel(pageNames[i]);title->setObjectName("pageHeading");headings->addWidget(title);
        auto subtitle=new QLabel(subtitles[i]);subtitle->setObjectName("pageSubtitle");headings->addWidget(subtitle);
        strip->addLayout(headings,1);
        auto art=new StudioArtwork(i+1,banner);art->setFixedWidth(180);strip->addWidget(art);
        static_cast<QVBoxLayout*>(page->layout())->insertWidget(0,banner);
    }
    view->goSearch->setIcon(QIcon(":/icons/search.svg"));
    view->goBench->setIcon(QIcon(":/icons/performance.svg"));
    view->tables->parentWidget()->setMaximumWidth(224);
    view->tables->setMaximumWidth(QWIDGETSIZE_MAX);
    const QList<QLabel*> metrics{view->tableCount,view->recordCount,view->dbName};
    const QStringList symbols={":/icons/explorer.svg",":/icons/performance.svg",":/icons/logo.svg"};
    for(int i=0;i<metrics.size();++i){
        auto panel=metrics[i]->parentWidget();
        auto stack=static_cast<QVBoxLayout*>(panel->layout());
        auto caption=stack->itemAt(0)->widget();stack->removeWidget(caption);
        auto row=new QHBoxLayout;row->addWidget(caption,1);
        auto icon=new QLabel;icon->setFixedSize(24,24);icon->setAlignment(Qt::AlignCenter);
        icon->setPixmap(QIcon(symbols[i]).pixmap(QSize(18,18),devicePixelRatioF()));
        row->addWidget(icon);stack->insertLayout(0,row);
    }
    view->newTable->setIcon(QIcon(":/icons/create.svg"));
    view->add->setIcon(QIcon(":/icons/create.svg"));
    ui->footer->hide();
    refresh();
    updateRecentFiles();
}

MainWindow::~MainWindow(){delete view;delete ui;}
void MainWindow::navigate(int p){
    if(database.path.empty()){chooseDatabase(false);if(database.path.empty())return;}
    ui->content->parentWidget()->hide();
    workspace->show();
    view->pages->setCurrentIndex(p);
    if(p==0)ui->dashboard->setChecked(true);
    ui->barTitle->setText(QFileInfo(QString::fromStdString(database.path)).fileName());
}
void MainWindow::refresh(){
    findChild<QPushButton*>("saveDatabase")->setEnabled(!database.path.empty());
    view->sortRun->setText("Sort");
    data.clear();
    for(const auto &table:database.tables){
        TableDisplay t;t.name=QString::fromStdString(table.name);
        for(const auto &col:table.columns){t.columns<<QString::fromStdString(col.name);t.types<<dbx::dataTypeName(col.type);}
        for(const auto &record:table.records){QStringList row;for(const auto &v:record.values)row<<display(v);t.rows<<row;}
        data<<t;
    }
    updateSaveBadge();
    view->newRecord->setEnabled(!data.isEmpty());view->add->setEnabled(!data.isEmpty());
    if(data.isEmpty()){
        fill(view->records,{},{});view->tableName->setText("Create a table to add records");
        for(auto grid:{view->sortResults,view->findResults,view->comparison,view->benchmarks})fill(grid,{},{});
        for(auto graphic:{matchesGraphic,orderGraphic,schemaGraphic})graphic->setData({},{});
        view->sortCount->setText("—");view->sortOrder->setText("—");view->findStatus->setText("Choose a table to search");
        view->edit->setEnabled(false);view->remove->setEnabled(false);
    }
    QStringList names;
    QList<QStringList> rows;
    int count=0;
    for(const auto &t:data){
        names<<t.name;count+=t.rows.size();
        rows.append({t.name,QString::number(t.columns.size()),QString::number(t.rows.size())});
    }
    view->dbName->setText(QFileInfo(QString::fromStdString(database.path)).fileName());
    view->tableCount->setText(QString::number(data.size()));
    view->recordCount->setText(QString::number(count));
    QList<int> sizes;
    for(const auto &table:data)sizes<<int(table.rows.size());
    distribution->setData(names,sizes);
    fill(view->catalog,{"Table name","Columns","Records"},rows);
    filterRows(view->catalog,view->filterTables->text());
    view->catalog->setToolTip("Double-click a table to explore its records");
    view->tables->clear();view->tables->addItems(names);view->tables->setCurrentRow(current);
    QIcon tableIcon(":/icons/explorer.svg");
    tableIcon.addFile(":/icons/table-selected.svg",{},QIcon::Selected);
    for(int i=0;i<view->tables->count();++i)view->tables->item(i)->setIcon(tableIcon);
    for(auto combo:{view->findTable,view->sortTable,view->benchTable}){
        int selected=qMax(0,combo->currentIndex());
        combo->clear();combo->addItems(names);combo->setCurrentIndex(qMin(selected,int(names.size())-1));
    }
}
void MainWindow::showRecords(){
    const auto &t=data[current];
    view->tableName->setText(t.name+"   ·   "+QString::number(t.rows.size())+" records");
    fill(view->records,t.columns,t.rows);
    filterRows(view->records,view->filter->text());
    if(!t.rows.isEmpty())view->records->selectRow(0);
    view->edit->setEnabled(!t.rows.isEmpty());view->remove->setEnabled(!t.rows.isEmpty());
}
void MainWindow::configureLab(bool sort){
    int i=(sort?view->sortTable:view->findTable)->currentIndex();
    auto columns=sort?view->sortColumn:view->findColumn;
    QString previous=columns->currentText();
    columns->clear();
    if(i>=0){columns->addItems(data[i].columns);int j=columns->findText(previous);if(j>=0)columns->setCurrentIndex(j);}
}
void MainWindow::runLab(bool sort){
    int i=(sort?view->sortTable:view->findTable)->currentIndex();
    int c=(sort?view->sortColumn:view->findColumn)->currentIndex();
    if(i<0||c<0)return;
    const auto &table=database.tables[i];const auto &t=data[i];
    std::string error;std::vector<size_t> positions;
    dbx::OperationStats stats;
    if(sort){
        auto order=view->order->currentIndex()?dbx::SortOrder::Descending:dbx::SortOrder::Ascending;
        dbx::sortRecords(table,c,static_cast<dbx::SortAlgorithm>(view->sortAlgorithm->currentIndex()),order,positions,stats,error);
    }else{
        dbx::Value value;dbx::SearchResult result;
        if(dbx::parseValue(view->query->text().toStdString(),table.columns[c].type,value,error))
            dbx::searchRecords(table,c,value,static_cast<dbx::SearchAlgorithm>(view->findAlgorithm->currentIndex()),result,error);
        positions=std::move(result.recordIndices);stats=result.stats;
    }
    if(!error.empty()){QMessageBox::warning(this,"Algorithm",QString::fromStdString(error));return;}
    QList<QStringList> rows,pairs;QStringList labels;QList<int> ranks;
    for(auto index:positions){
        if(sort){
            pairs.append({t.rows[rows.size()][c],t.rows[index][c]});
            if(labels.size()<18){labels<<t.rows[index][c];ranks<<int(index+1);}
        }
        rows<<t.rows[index];
    }
    fill(sort?view->sortResults:view->findResults,t.columns,rows);
    if(sort){
        fill(view->comparison,{"Before","After"},pairs);orderGraphic->setData(labels,ranks);
        view->sortCount->setText(QString::number(rows.size()));
        view->sortOrder->setText(view->order->currentText());
        view->sortRun->setText(QString("Sort again   ·   %1 ms   ·   %2 comparisons   ·   %3 moves").arg(stats.milliseconds).arg(stats.comparisons).arg(stats.moves));
    }else{
        matchesGraphic->setData({"Matched","Other records"},{int(rows.size()),int(t.rows.size()-rows.size())});
        view->findStatus->setText(QString("%1 matches   ·   Build %2 ms   ·   Search %3 ms   ·   %4 comparisons").arg(rows.size()).arg(stats.buildMilliseconds).arg(stats.milliseconds).arg(stats.comparisons));
    }
}
void MainWindow::benchmark(){
    int i=view->benchTable->currentIndex(),c=benchColumn->currentIndex();if(i<0||c<0)return;
    const auto &t=database.tables[i];std::vector<dbx::BenchmarkRow> results;
    const bool sorting=view->benchType->currentIndex()!=0;
    const auto order=benchOrder->currentIndex()?dbx::SortOrder::Descending:dbx::SortOrder::Ascending;
    dbx::Value value;std::string error;
    if(!sorting){
        if(!dbx::parseValue(benchValue->text().toStdString(),t.columns[c].type,value,error)){QMessageBox::warning(this,"Search value",QString::fromStdString(error));return;}
    }
    QProgressDialog progress("Measuring algorithms…",QString(),0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    QFutureWatcher<std::vector<dbx::BenchmarkRow>> watcher;
    QEventLoop loop;
    connect(&watcher,&QFutureWatcherBase::finished,&loop,&QEventLoop::quit);
    progress.show();
    watcher.setFuture(QtConcurrent::run([table=t,c,sorting,order,value]{
        return sorting?dbx::Benchmark::sorting(table,c,order):dbx::Benchmark::search(table,c,value);
    }));
    if(!watcher.isFinished())loop.exec();
    results=watcher.result();
    QList<QStringList> rows;
    for(const auto &r:results)rows.append({QString::fromStdString(r.algorithm),QString::number(r.buildMilliseconds),QString::number(r.operationMilliseconds),QString::number(r.buildComparisons),QString::number(r.comparisons),QString::number(r.moves),QString::number(r.matches),QString::fromStdString(r.note)});
    for(auto &row:rows)row<<"—";
    fill(view->benchmarks,{"Algorithm","Build ms","Run ms","Build cmp","Run cmp","Moves","Matches","Note","Score"},rows);
    std::vector<int> ranked;
    for(int row=0;row<int(results.size());++row)
        if(results[row].note.empty())ranked.push_back(row);
    std::stable_sort(ranked.begin(),ranked.end(),[&](int a,int b){
        return results[a].operationMilliseconds < results[b].operationMilliseconds;
    });
    for(int position=0;position<int(ranked.size());++position){
        const int row=ranked[position];
        const double best=results[ranked.front()].operationMilliseconds;
        const double worst=results[ranked.back()].operationMilliseconds;
        const int score=best==worst?100:qRound(100*(worst-results[row].operationMilliseconds)/(worst-best));
        auto scoreItem=view->benchmarks->item(row,8);
        scoreItem->setText(QString::number(score)+" / 100");
        scoreItem->setTextAlignment(Qt::AlignCenter);
        QFont scoreFont=scoreItem->font();scoreFont.setBold(true);scoreItem->setFont(scoreFont);
        scoreItem->setBackground(QColor("#e3ebff"));scoreItem->setForeground(QColor("#203f85"));
        scoreItem->setToolTip("Relative run-time score within this benchmark. Equal run times receive equal scores.");
        // With fewer than four completed runs, assign overlapping ranks to the nearer end.
        int fromEnd=int(ranked.size())-1-position;
        if(std::min(position,fromEnd)>=2 || position==fromEnd)continue;
        bool fast=position<fromEnd;
        view->benchmarks->item(row,7)->setText(fast?"Fastest group":"Slowest group");
        for(int column=0;column<8;++column){
            auto item=view->benchmarks->item(row,column);
            item->setBackground(QColor(fast?"#c9efdb":"#f9d5d7"));
            item->setForeground(QColor(fast?"#124a32":"#792630"));
        }
    }
    view->benchmarks->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    view->benchmarks->horizontalHeader()->setSectionResizeMode(7,QHeaderView::Stretch);
    view->benchmarks->horizontalHeader()->setSectionResizeMode(8,QHeaderView::Fixed);
    view->benchmarks->setColumnWidth(8,104);
    view->benchmarks->horizontalHeaderItem(8)->setTextAlignment(Qt::AlignCenter);
}

void MainWindow::schemaDialog(){
    QDialog dialog(this);
    Ui::SchemaDialog d;
    d.setupUi(&dialog);
    fill(d.columns,{"Column name","Data type"},{});
    auto append=[&]{
        int r=d.columns->rowCount();d.columns->insertRow(r);
        auto name=new QLineEdit;
        name->setPlaceholderText("Column name");
        d.columns->setCellWidget(r,0,name);
        auto type=new QComboBox;
        for(int id=1;id<=5;++id)type->addItem(dbx::dataTypeName(static_cast<dbx::DataType>(id)),id);
        d.columns->setCellWidget(r,1,type);
        d.columns->selectRow(r);
    };
    append();
    connect(d.append,&QPushButton::clicked,&dialog,append);
    connect(d.drop,&QPushButton::clicked,&dialog,[&]{int r=d.columns->currentRow();if(r>=0)d.columns->removeRow(r);});
    connect(d.cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(d.submit,&QPushButton::clicked,&dialog,[&]{
        std::vector<dbx::Column> columns;
        for(int r=0;r<d.columns->rowCount();++r){
            auto name=qobject_cast<QLineEdit*>(d.columns->cellWidget(r,0))->text().trimmed();
            auto type=qobject_cast<QComboBox*>(d.columns->cellWidget(r,1))->currentData().toInt();
            columns.push_back({name.toStdString(),static_cast<dbx::DataType>(type)});
        }
        std::string error;
        if(!dbx::createTable(database,d.name->text().trimmed().toStdString(),columns,error)){QMessageBox::warning(&dialog,"Table schema",QString::fromStdString(error));return;}
        current=database.tables.size()-1;dialog.accept();changed();navigate(1);
    });
    dialog.exec();
}
void MainWindow::recordDialog(bool editing){
    if(data.isEmpty())return;
    auto &t=data[current];
    int r=view->records->currentRow();
    if(editing && (r<0 || view->records->isRowHidden(r)))return;
    QDialog dialog(this);
    Ui::RecordDialog d;
    d.setupUi(&dialog);
    QString title=editing?"Edit Record":"Add New Record";
    dialog.setWindowTitle(title);d.heading->setText(title+"   ·   "+t.name);
    QList<QLineEdit*> fields;
    for(int i=0;i<t.columns.size();++i){
        auto input=new QLineEdit;
        input->setPlaceholderText(t.types[i]=="BOOLEAN"?"true / false":t.types[i]);
        if(editing)input->setText(t.rows[r][i]);
        d.form->addRow(t.columns[i],input);fields<<input;
    }
    dialog.resize(400,qBound(240,150+int(fields.size())*45,570));
    connect(d.cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(d.submit,&QPushButton::clicked,&dialog,[&]{
        auto &table=database.tables[current];std::vector<dbx::Value> values;std::string error;
        for(int i=0;i<fields.size();++i){
            dbx::Value value;
            if(!dbx::parseValue(fields[i]->text().toStdString(),table.columns[i].type,value,error)){
                QMessageBox::warning(&dialog,t.columns[i],QString::fromStdString(error));fields[i]->setFocus();return;
            }
            values.push_back(std::move(value));
        }
        uint64_t id=0;
        bool ok=editing?dbx::updateRecord(table,table.records[r].id,values,error):dbx::insertRecord(table,values,id,error);
        if(!ok){QMessageBox::warning(&dialog,"Record",QString::fromStdString(error));return;}
        dialog.accept();changed();navigate(1);
    });
    dialog.exec();
}
void MainWindow::changed(){dirty=true;refresh();}
void MainWindow::updateSaveBadge(){
    const bool open=!database.path.empty();
    ui->status->setText(!open?"No database open":dirty?"●  Unsaved changes":"✓  Saved");
    ui->status->setAlignment(Qt::AlignCenter);
    ui->status->setStyleSheet(QString("QLabel#status {color:%1;background:%2;border-radius:11px;padding:4px 11px;font-weight:600;}")
        .arg(!open?"#4b5a72":dirty?"#8c2031":"#106345",!open?"#edf1f7":dirty?"#fbe0e4":"#d4f2e3"));
}
bool MainWindow::saveDatabase(dbx::Database &db){
    QTemporaryDir temp;
    QString target=QString::fromStdString(db.path), staging=temp.filePath("staged.dbx");
    std::string error;
    if(!temp.isValid())error="Could not create a temporary directory.";
    else{
        const auto original=db.path;db.path=staging.toStdString();
        bool saved=dbx::Storage::save(db,error);db.path=original;
        if(saved){
            QFile input(staging);QSaveFile output(target);
            if(input.open(QIODevice::ReadOnly)&&output.open(QIODevice::WriteOnly)){
                while(!input.atEnd()){
                    QByteArray bytes=input.read(65536);
                    if(bytes.isEmpty()||output.write(bytes)!=bytes.size()){output.cancelWriting();break;}
                }
                if(input.error()==QFileDevice::NoError && output.commit())return true;
            }
            error=output.errorString().toStdString();
        }
    }
    QMessageBox::warning(this,"Save database",QString::fromStdString(error));return false;
}
bool MainWindow::confirmChanges(){
    if(!dirty)return true;
    auto answer=QMessageBox::question(this,"Unsaved changes","Save changes to the current database?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);
    if(answer==QMessageBox::Save){if(!saveDatabase(database))return false;dirty=false;updateSaveBadge();return true;}
    return answer==QMessageBox::Discard;
}
void MainWindow::chooseDatabase(bool create){
    QString path=create?QFileDialog::getSaveFileName(this,"Create Database",{},"DBX database (*.dbx)",nullptr,QFileDialog::DontConfirmOverwrite):QFileDialog::getOpenFileName(this,"Open Database",{},"DBX database (*.dbx)");
    if(path.isEmpty())return;
    openPath(path,create);
}
void MainWindow::importDatabase(){
    const auto source=QFileDialog::getOpenFileName(this,"Import Database",{},
        "Supported files (*.sqlite *.sqlite3 *.db *.json *.csv);;SQLite (*.sqlite *.sqlite3 *.db);;JSON (*.json);;CSV (*.csv)");
    if(source.isEmpty())return;
    const QFileInfo info(source);
    auto destination=QFileDialog::getSaveFileName(this,"Save Converted DBX",
        info.dir().filePath(info.completeBaseName()+".dbx"),"DBX database (*.dbx)",nullptr,QFileDialog::DontConfirmOverwrite);
    if(destination.isEmpty())return;
    if(!destination.endsWith(".dbx",Qt::CaseInsensitive))destination+=".dbx";
    if(QFileInfo::exists(destination) &&
        QMessageBox::question(this,"Replace DBX file","Replace the existing destination if conversion succeeds?")!=QMessageBox::Yes)return;
    if(!database.path.empty() &&
        QFileInfo(destination).canonicalFilePath()==QFileInfo(QString::fromStdString(database.path)).canonicalFilePath()){
        QMessageBox::warning(this,"Import Database","Choose a destination other than the database currently open.");
        return;
    }

    QProgressDialog progress("Converting to DBX…",QString(),0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setWindowFlags(Qt::Dialog|Qt::CustomizeWindowHint|Qt::WindowTitleHint);
    progress.setMinimumDuration(0);
    QFutureWatcher<QString> watcher;
    connect(&watcher,&QFutureWatcherBase::finished,&progress,&QDialog::accept,Qt::QueuedConnection);
    watcher.setFuture(QtConcurrent::run([source,destination]{return convertDatabase(source,destination);}));
    progress.exec();
    watcher.waitForFinished();
    const auto error=watcher.result();
    if(!error.isEmpty()){QMessageBox::warning(this,"Import Failed",error);return;}
    updateRecentFiles(destination);
    QMessageBox::information(this,"Import Complete","Saved "+QDir::toNativeSeparators(destination)+
        "\n\nYou can open it from Recently Opened Databases.");
}
void MainWindow::openPath(QString path,bool create){
    if(create && !path.endsWith(".dbx",Qt::CaseInsensitive))path+=".dbx";
    if(create && QFileInfo::exists(path) && QMessageBox::question(this,"Replace database","Replace the existing file?")!=QMessageBox::Yes)return;
    if(!confirmChanges())return;
    dbx::Database next;next.path=path.toStdString();std::string error;
    if(create){if(!saveDatabase(next))return;}
    else if(!dbx::Storage::load(path.toStdString(),next,error)){QMessageBox::warning(this,"Open database",QString::fromStdString(error));return;}
    database=std::move(next);dirty=false;current=0;
    ui->footer->show();ui->footer->setText("Current database    ·    "+path);
    view->filter->clear();view->filterTables->clear();view->query->clear();
    updateRecentFiles(path);refresh();navigate(0);
}
void MainWindow::updateRecentFiles(const QString &path){
    QSettings settings("DBX Studio","DBX Studio");
    QStringList history=settings.value("recentFiles").toStringList(),recent;
    if(!path.isEmpty())history.prepend(path);
    for(const auto &entry:history){
        QFileInfo info(entry);
        if(info.isFile() && !recent.contains(info.canonicalFilePath(),Qt::CaseInsensitive))
            recent.append(info.canonicalFilePath());
    }
    recent=recent.mid(0,6);settings.setValue("recentFiles",recent);
    for(auto button:ui->recentCard->findChildren<QPushButton*>()){ui->recentLayout->removeWidget(button);button->hide();button->deleteLater();}
    ui->sectionTitle->setVisible(!recent.isEmpty());ui->recentCard->setVisible(!recent.isEmpty());
    ui->empty->hide();
    for(const auto &file:recent){
        auto button=new QPushButton(QIcon(":/icons/open.svg"),QFileInfo(file).fileName());
        button->setToolTip(file);ui->recentLayout->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,file]{if(QFileInfo(file).isFile())openPath(file,false);else updateRecentFiles();});
    }
}
void MainWindow::closeEvent(QCloseEvent *event){if(confirmChanges())event->accept();else event->ignore();}
