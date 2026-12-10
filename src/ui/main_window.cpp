// Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
// Copyright (C) 2026 Artemii Fedotov (n45037)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as published
// by the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "ui/main_window.h"

#include <QAction>
#include <QFont>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>

MainWindow::MainWindow(QString aboutText, QWidget* parent)
    : QMainWindow(parent), aboutText_(std::move(aboutText)) {
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("Huginn"));
    resize(1024, 700);
    setMinimumSize(760, 500);

    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    auto* quitAction = fileMenu->addAction(tr("&Quit"));
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    auto* aboutAction = helpMenu->addAction(tr("&About Huginn"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);

    auto* state = new QLabel(tr("Not connected"), this);
    state->setObjectName(QStringLiteral("connectionStateLabel"));
    state->setAlignment(Qt::AlignCenter);
    QFont stateFont = state->font();
    stateFont.setPointSize(stateFont.pointSize() + 3);
    state->setFont(stateFont);
    state->setStyleSheet(QStringLiteral("color: palette(mid);"));
    setCentralWidget(state);

    statusBar()->showMessage(tr("Not connected"));
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About Huginn"), aboutText_);
}
