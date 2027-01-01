#pragma once

#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

// The content of the plugin's tab
class MapTemplateManagerWidget : public QWidget {
    Q_OBJECT
public:
    explicit MapTemplateManagerWidget(QWidget* parent = nullptr);

    // Looks for what has changed outside of the plugin. Called every time that the tab is opened
    void refresh();

private:
    QGroupBox* createUdkBox();

    void setUdkFolder(const QString& folder);
    void updateUdkFolder();

    // UDK
    QString mSharedUdk;    // The toolkit's folder when it was last read or written
    QLineEdit mUdkEdit;
    QPushButton mUdkButton;
    QLabel mUdkStatus;
    QString mUdkProblem;
};
