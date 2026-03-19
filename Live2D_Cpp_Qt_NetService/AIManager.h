/*
* AI的相关操作
*/

#pragma once

#include "ALL-AI.hpp"
#include "json.hpp"

#include <QStringList>
#include <QString>
#include <string>
#include <QJsonObject>
#include <QJsonDocument>

class AIManager {
public:
	static AIManager& instance();

	// 初始化
	void InitAIManager(const QString qstr_url, const QString qstr_apiKey);
	bool InitAIManager(const std::string& str_url, const std::string& str_apiKey);
	void ReInitAIManager(const QString qstr_url, const QString qstr_apiKey);
	void ReInitAIManager(const std::string& str_url, const std::string& str_apiKey);
	// 设置URL
	void SetURL(const QString& qstr_url);
	// 重新设置url
	void ResetURL(const QString& qstr_url);
	// 设置api key
	void SetAPIKey(const QString& qstr_apiKey);
	// 重新设置api key
	void ResetAPIKey(const QString& qstr_apiKey);
	// 获取模型信息
	std::string GetAIReply(const nlohmann::json& req);

private:
	AIManager();
	~AIManager();
private:

	std::unique_ptr<ALL_AI::AI> m_ai;

	std::string m_url;
	std::string m_api_key;
};