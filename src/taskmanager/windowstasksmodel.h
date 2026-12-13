/*
    SPDX-FileCopyrightText: 2026 KFenetre contributors

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#pragma once

#include "abstractwindowtasksmodel.h"

#include <memory>

#include "taskmanager_export.h"

namespace TaskManager
{
/**
 * @short A tasks model sourced from top-level windows on Windows.
 *
 * Uses a shell hook window (RegisterShellHookWindow) for live updates and
 * EnumWindows for the initial set. Only windows that would appear on the
 * Windows taskbar are listed.
 */
class TASKMANAGER_EXPORT WindowsTasksModel : public AbstractWindowTasksModel
{
    Q_OBJECT

public:
    explicit WindowsTasksModel(QObject *parent = nullptr);
    ~WindowsTasksModel() override;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex index(int row, int column = 0, const QModelIndex &parent = QModelIndex()) const override;

    void requestActivate(const QModelIndex &index) override;
    void requestClose(const QModelIndex &index) override;
    void requestToggleMinimized(const QModelIndex &index) override;
    void requestToggleMaximized(const QModelIndex &index) override;
    void requestToggleKeepAbove(const QModelIndex &index) override;

private:
    class Private;
    const std::unique_ptr<Private> d;
};

}
